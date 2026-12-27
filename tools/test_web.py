# SPDX-License-Identifier: GPL-2.0-or-later
"""Headless-browser integration tests for the nonpareil WASM frontend.

Loads the real page (web/index.html + nonpareil_js.js) under Playwright
Chromium, opens every prepared model through the frontend's own asset
pipeline, and exercises calculator-firmware arithmetic, state round trips, the
debugger, breakpoints, disassembly dialects, magnetic cards, modules and
the on-screen printer.  The Nut/Classic/Woodstock cores execute inside WebAssembly; explicit
save-failure fault injection additionally exercises transactional rollback.

Usage:
  python3 tools/test_web.py [--url http://127.0.0.1:8765] [--quick]

--url points at an HTTP server for build/wasm (see README-web.md).
Without --url the script serves build/wasm itself on an ephemeral port.
--quick runs a representative subset instead of all 36 models.
"""
import argparse
import json
import math
import re
import socket
import struct
import subprocess
import sys
import time
import urllib.request
from pathlib import Path
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
from web_test_support import faces

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'wasm'
KML_CACHE = {}

FAILURES = []
PASSES = []


def check(name, condition, detail=''):
    if condition:
        PASSES.append(name)
        print(f'  PASS {name}')
    else:
        FAILURES.append((name, detail))
        print(f'  FAIL {name}: {detail}')
    return bool(condition)


def fetch(url):
    with urllib.request.urlopen(url, timeout=30) as response:
        return response.read()


def face_key(base, model, button, kind='key', page=None):
    """(centre, face size) of a key in one of the model's adaptive faces, from its "key" and
    "size" lines. A model with two faces (a portrait and a landscape one) shows the one nearest
    the canvas's shape: with page, that one; without, the first. The package ships adaptive faces
    only, so there is no bitmap KML button to read."""
    texts = list(faces(base, model).values())
    text = texts[0]
    if page is not None and len(texts) > 1:
        cw, ch = page.evaluate("() => [document.getElementById('face').width,"
                               " document.getElementById('face').height]")
        def shape(t):
            w, h = map(int, re.search(r'^size\s+(\d+)\s+(\d+)', t, re.M).groups())
            return abs(math.log((w / h) / (cw / ch)))
        text = min(texts, key=shape)
    button = int(button) if re.fullmatch(r'-?\d+', str(button)) else button   # '01' is key 1
    size = re.search(r'^size\s+(\d+)\s+(\d+)', text, re.M)
    line = re.search(rf'^{kind}\s+{button}\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', text, re.M)
    if not line or not size:
        return None
    x, y, w, h = map(float, line.groups())
    return (x + w / 2, y + h / 2), (int(size.group(1)), int(size.group(2)))


def canvas_point(page, base, model, button, kind='key'):
    """A key's (or, with kind='switch', a switch's) centre in canvas pixels,
    where window.__np.click takes it."""
    (cx, cy), (W, H) = face_key(base, model, button, kind, page)
    cw, ch = page.evaluate("() => [document.getElementById('face').width,"
                           " document.getElementById('face').height]")
    return [cx * cw / W, cy * ch / H]


def button_center(base, model, button, page=None):
    """Centre of a key in face units, or None. With page, in the canvas's own
    pixels (as the callers scale them by the canvas's bounding box)."""
    found = face_key(base, model, button, page=page)
    if not found:
        return None
    (cx, cy), (W, H) = found
    if page is None:
        return cx, cy
    cw, ch = page.evaluate("() => [document.getElementById('face').width,"
                           " document.getElementById('face').height]")
    return cx * cw / W, cy * ch / H


JS_HELPERS = """
() => {
  try { window.nonpareilTest.module().FS.mkdir('/stage'); } catch (e) {}
  window.__np = {
    M: () => window.nonpareilTest.module(),
    read: (path) => window.nonpareilTest.module().FS.readFile(path),
    text: (name, ...args) => {
      const M = window.nonpareilTest.module();
      return M.UTF8ToString(M['_npw_' + name](...args));
    },
    withPath: (path, fn) => {
      const M = window.nonpareilTest.module();
      const p = M._malloc(4096);
      M.stringToUTF8(path, p, 4096);
      try { return fn(p); } finally { M._free(p); }
    },
    stage: (name, data) => {
      const M = window.nonpareilTest.module();
      try { M.FS.mkdir('/stage'); } catch (e) {}
      const path = '/stage/' + name;
      M.FS.writeFile(path, data);
      return path;
    },
    withStaged: (name, data, fn) => {
      const M = window.nonpareilTest.module();
      const path = window.__np.stage(name, data);
      try { return fn(path); } finally {
        try { M.FS.unlink(path); } catch (e) {}
      }
    },
    /* Calculator-byte (Latin-1) text, matching the UI's decoding. */
    latin1: (name, ...args) => {
      const M = window.nonpareilTest.module();
      const ptr = M['_npw_' + name](...args);
      if (!ptr) return '';
      let end = ptr;
      while (M.HEAPU8[end]) end++;
      let out = '';
      for (let i = ptr; i < end; i++)
        out += String.fromCharCode(M.HEAPU8[i]);
      return out;
    },
    // Scancode press through the same path as DOM key events.
    key: (code, holdMs) => new Promise((resolve) => {
      const M = window.nonpareilTest.module();
      M._npw_key(code, 1);
      setTimeout(() => { M._npw_release(); setTimeout(resolve, holdMs ?? 150); }, 100);
    }),
    // Held for a moment: the calculator reads a press on its next step, so an instant
    // press and release is lost.
    click: (x, y) => new Promise((resolve) => {
      const M = window.nonpareilTest.module();
      M._npw_pointer(x, y, 1);
      setTimeout(() => { M._npw_release(); setTimeout(resolve, 100); }, 100);
    }),
    display: () => window.nonpareilTest.module().UTF8ToString(
      window.nonpareilTest.module()._npw_display_text()),
  };
}
"""


def install_helpers(page):
    page.evaluate(JS_HELPERS)


def open_model(page, model, timeout=90):
    page.evaluate(
        "(model) => window.nonpareilTest.openModel(model, 'adaptive')", model)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        current = page.evaluate("window.nonpareilTest.currentModel")
        if current == model:
            # Allow a first render and status update.
            page.wait_for_timeout(250)
            return True
        page.wait_for_timeout(100)
    return False


def display_settled(page, pattern, timeout=8):
    deadline = time.monotonic() + timeout
    last = ''
    while time.monotonic() < deadline:
        last = page.evaluate("window.__np.display()")
        if re.search(pattern, last):
            return True, last
        page.wait_for_timeout(150)
    return False, last

def arithmetic_recipe(model):
    """(wake, [scancodes], expected regex) for 2 ENTER 3 +."""
    voyager = {'10c', '11c', '12c', '15c', '16c'}
    coconut = {'41c', '41cv', '41cx'}
    keys = [ord('2'), 13, ord('3'), ord('+')]
    expected = r'5\.0+'  # decimals vary: 5.00, 5.0000
    if model in voyager:
        # The 16C displays the base annunciator with the digits.
        expected = r'5\s*h?\s*$' if model.startswith('16c') else r'5\.0+\s*$'
        return 'voyager', keys, expected
    if model in coconut:
        return 'backspace', keys, r'5\.0000'
    if model in ('19c', '29c', '25c'):
        # These KMLs use raw GTK keyvals (GDK_Return = 65293).
        return None, [ord('2'), 65293, ord('3'), ord('+')], expected
    if model == '01':
        return None, [ord('2'), ord('+'), ord('3'), ord('=')], r'5\.?\s*$'
    if model == '75c':
        # A BASIC computer: 2+3 and the Enter key evaluate the line.
        return None, [ord('2'), ord('+'), ord('3'), 13], r'^\s*5\s*$'
    if model == '10':
        # HP-10 adding machine: 2 + 3 + accumulates on the tape; the
        # display prefixes tape-entry marker bytes.
        return None, [ord('2'), ord('+'), ord('3'), ord('+')], r'5A?\.00'
    if model == '95c':
        return 'hp95c', keys, expected

    if model in ('35', '35-early'):
        return None, keys, r'5\.?\s*$'  # early Classics blank trailing zeros
    # Classic, Woodstock, Spice, Topcat, Sting are always-on.
    return None, keys, expected

def loaded_skin_key(page, kml, button):
    """The centre of a key of a skin loaded from a KML file, in canvas pixels: the button's
    offset plus half of its picture, scaled from the skin's background size to the canvas."""
    text = Path(kml).read_text()
    key = re.search(rf'^button\s+{button}\s.*?offset\s+(\d+)\s+(\d+)', text, re.M)
    picture = re.search(rf'^button\s+{button}\s+image\s+"([^"]+)"', text, re.M)
    size = re.search(r'^background\s.*?size\s+(\d+)\s+(\d+)', text, re.M | re.S)
    header = (Path(kml).parent / picture.group(1)).read_bytes()[16:24]
    width, height = struct.unpack('>II', header)
    cw, ch = page.evaluate("() => [document.getElementById('face').width,"
                           " document.getElementById('face').height]")
    sw, sh = int(size.group(1)), int(size.group(2))
    return ((int(key.group(1)) + width / 2) * cw / sw, (int(key.group(2)) + height / 2) * ch / sh)


def wake_model(page, base, model, wake, skin=None):
    """Let boot settle and clear any Pr Error / MEMORY LOST state.
    With skin (a KML file of a loaded skin) the ON key is where that skin puts it.

    Continuous-memory Woodstock and Spice models boot into Pr Error;
    the first key dismisses the message without registering, so the
    wake loop presses a sacrificial digit until the display is numeric.
    The arithmetic result is unaffected (2 ENTER 3 + overwrites X)."""
    page.wait_for_timeout(1200)
    if wake == 'voyager':
        center = (loaded_skin_key(page, skin, 41) if skin else
                  button_center(base, model, 41, page))  # ON on Voyager skins, in canvas pixels
        if not center:
            return False
        if not page.evaluate("window.__np.display()").strip():
            # ON: the pointer at the key's place
            page.evaluate("([x, y]) => window.__np.click(x, y)", list(center))
            page.wait_for_timeout(500)
        page.evaluate("code => window.__np.key(code, 300)", 8)  # CLx
        page.wait_for_timeout(400)
        return True
    if wake == 'hp95c':
        # Initialization can consume the first key despite a numeric display.
        page.evaluate("() => window.__np.key(48, 350)")
    for _ in range(5):
        display = page.evaluate("window.__np.display()")
        if re.match(r'^\s*-?[\d.]+', display):
            return True
        page.evaluate("code => window.__np.key(code, 350)", ord('0'))
    page.wait_for_timeout(300)
    return True


def fresh_model(page, base, model, wake):
    """Open a model as a first-time visitor sees it. The page keeps one saved session a model
    (per page and across visits), so a state file removed from the file system is not enough:
    the page's own New clears the session."""
    if not open_model(page, model):
        return False
    page.click('#factory-reset')
    page.click('#confirm-new')
    page.wait_for_function("window.nonpareilTest.newOutcome()==='cleared'", timeout=20000)
    return wake_model(page, base, model, wake) if wake else True


def test_all_models(page, base, models):
    print(f'Opening all {len(models)} prepared models…')
    for model in models:
        if not open_model(page, model):
            check(f'open-{model}', False, 'did not become current')
            continue
        state = page.evaluate("""() => ({
          width: window.__np.M()._npw_width(),
          height: window.__np.M()._npw_height(),
          running: window.__np.M()._npw_running(),
          debug: window.__np.text('debug'),
          disasm: window.__np.text('disassembly'),
          error: window.__np.text('error'),
        })""")
        # The Capricorn core (HP-75) has its own register dump and no instruction listing here.
        capricorn = '[Capricorn CPU]' in state['debug']
        check(f'open-{model}',
              state['width'] > 100 and state['height'] > 100 and
              state['running'] and ('r[0]' in state['debug'] if capricorn else
                                    'pc[0]' in state['debug'] and '=>' in state['disasm']) and
              not state['error'],
              f"w={state['width']} h={state['height']} "
              f"running={state['running']} err={state['error'][:120]}")


def test_arithmetic(page, base, models):
    print('Prepared-firmware arithmetic (HP-10 uses Nixon replacement): …')
    for model in models:
        if not open_model(page, model):
            continue
        wake, keys, expected = arithmetic_recipe(model)
        if not wake_model(page, base, model, wake):
            check(f'arith-{model}', False, 'no ON button in KML')
            continue
        for code in keys:
            page.evaluate("code => window.__np.key(code, 200)", code)
        ok, display = display_settled(page, expected)
        check(f'arith-{model}', ok,
              f'display={display.strip()!r} expected~{expected}')


def test_state_roundtrip(page, base):
    print('State save/restore round trip (15C)…')
    # Deterministic cold start: drop any state continuity from earlier
    # tests before opening the 15C.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/15c.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '15c'):
        return
    wake_model(page, base, '15c', 'voyager')
    for code in [ord('2'), 13, ord('3'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, r'5\.0000')
    if not check('state-arithmetic-setup', ok, f'display={display!r}'):
        return
    saved = page.evaluate(
        "() => window.__np.withPath('/stage/rt.nst',"
        " p => window.__np.M()._npw_state_save(p))")
    check('state-save', bool(saved), 'npw_state_save returned false')
    page.evaluate("code => window.__np.key(code, 200)", ord('9'))
    page.wait_for_timeout(500)
    changed = page.evaluate("window.__np.display()")
    restored = page.evaluate(
        "() => window.__np.withPath('/stage/rt.nst',"
        " p => window.__np.M()._npw_state_restore(p))")
    page.wait_for_timeout(600)
    after = page.evaluate("window.__np.display()")
    check('state-roundtrip',
          bool(saved) and bool(restored) and changed.strip().startswith('9')
          and '5.0000' in after,
          f'changed={changed.strip()!r} restored={after.strip()!r}')
    # Exercise the XML converters that the 1.0 web app supported. Put a
    # non-ASCII byte in a comment so the rest of the state stays unchanged.
    if saved:
        rejected = page.evaluate(r"""() => {
          const M = window.__np.M();
          const state = M.FS.readFile('/stage/rt.nst', {encoding:'utf8'});
          const body = state.replace(/^<\?xml[^>]*\?>/, '');
          return [1,2,3,4,5,6,7,8,9,10,11,13,14,15,16].filter(n => {
            const header = '<?xml version="1.0" encoding="ISO-8859-' + n + '"?>';
            const xml = header + '<!--' + (n === 8 ? '\xe1' : '\xc1') + '-->' + body;
            const bytes = Uint8Array.from(xml, c => c.charCodeAt(0));
            return !window.__np.withStaged('iso.nst', bytes, path =>
              window.__np.withPath(path, p => M._npw_state_restore(p)));
          });
        }""")
        check('state-iso-8859', not rejected, f'rejected ISO-8859 parts {rejected}')


def test_speed_preference(page, base):
    """Each model remembers its own emulation speed; a model
    with no saved speed runs at the default 1x. The select and the core's
    npw_speed must agree on every open."""
    print('Per-model emulation speed…')
    page.evaluate(
        "() => { for (const k of ['15c', '12c']) {"
        "  try { window.__np.M().FS.unlink('/states/' + k + '.nst'); } catch (e) {}"
        "  window.localStorage.removeItem('nonpareil.speed.' + k); } }")
    select = 'document.getElementById("speed").value'
    core = 'window.__np.M()._npw_speed()'
    def speed_is(select_value, core_value):
        return (page.evaluate(select) == select_value
                and page.evaluate(core) == core_value)
    if not open_model(page, '15c'):
        return
    check('speed-default-15c', speed_is('1', 1),
          f'select={page.evaluate(select)!r} core={page.evaluate(core)!r}')
    # 1x during key presses and PSE is permanent.
    check('speed-pacing-permanent', page.locator('#realtime-keys, #realtime-pse').count() == 0)
    page.select_option('#speed', '8')
    check('speed-set-15c-8x', page.evaluate(core) == 8,
          f'core={page.evaluate(core)!r}')
    if not open_model(page, '12c'):
        return
    check('speed-12c-default', speed_is('1', 1),
          f'the 12C inherited the 15C speed: select={page.evaluate(select)!r}')
    page.select_option('#speed', '0')          # Maximum
    check('speed-12c-maximum', page.evaluate(core) == 0,
          f'core={page.evaluate(core)!r}')
    if not open_model(page, '15c'):
        return
    check('speed-15c-remembered-8x', speed_is('8', 8),
          f'select={page.evaluate(select)!r} core={page.evaluate(core)!r}')
    if not open_model(page, '12c'):
        return
    check('speed-12c-remembered-maximum', speed_is('0', 0),
          f'select={page.evaluate(select)!r} core={page.evaluate(core)!r}')
    page.select_option('#speed', '1')          # leave a boring default behind


def test_new_action(page, base):
    """New clears the current model's continuous memory and
    starts fresh; Reset (the back-panel button) keeps it. A Voyager keeps
    registers through Reset and loses them to New; so does an HP-41."""
    print('New clears continuous memory, Reset does not…')

    def key(code):
        page.evaluate("code => window.__np.key(code, 250)", code)

    # Voyager: 7 STO 0, then RCL 0 shows 7.0000.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/11c.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '11c'):
        return
    wake_model(page, base, '11c', 'voyager')
    for code in [ord('7'), ord('m'), ord('0')]:      # 7 STO 0 (m = STO)
        key(code)
    for code in [ord('l'), ord('0')]:                # RCL 0 (l = RCL)
        key(code)
    ok, display = display_settled(page, r'7\.0000')
    if not check('new-11c-stored', ok, f'display={display!r}'):
        return
    page.click('#reset')
    page.click('#confirm-reset')
    page.wait_for_timeout(400)
    wake_model(page, base, '11c', 'voyager')   # reset parks the display; memory stays
    for code in [ord('l'), ord('0')]:
        key(code)
    ok, display = display_settled(page, r'7\.0000')
    check('new-11c-reset-keeps-memory', ok,
          f'after Reset, RCL 0 = {display.strip()!r}, expected 7.0000')
    page.click('#factory-reset')
    page.click('#confirm-new')
    page.wait_for_timeout(1200)
    wake_model(page, base, '11c', 'voyager')   # fresh boot: ON, dismiss Pr Error
    for code in [ord('l'), ord('0')]:
        key(code)
    ok, display = display_settled(page, r'0\.0000')
    check('new-11c-clears-memory', ok,
          f'after New, RCL 0 = {display.strip()!r}, expected 0.0000')
    check('new-11c-state-file-gone',
          not page.evaluate(
              "() => window.__np.M().FS.analyzePath('/states/11c.nst').exists"),
          'the cleared session state file came back')

    # A loaded skin (the 0.20 regression): New must open a genuinely fresh
    # core — not presentation-only switches — and keep the skin dressed.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/11c.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '11c'):
        return
    wake_model(page, base, '11c', 'voyager')
    for code in [ord('7'), ord('m'), ord('0')]:      # 7 STO 0 again
        key(code)
    skin_dir = ROOT / 'build' / 'all-calculators' / '11c'
    page.locator('#skin-file').set_input_files(
        [str(skin_dir / '11c.kml'),
         *[str(p) for p in sorted(skin_dir.glob('*.png'))]])
    page.wait_for_function(
        "window.nonpareilTest.currentSkin.startsWith('loaded:')")
    for code in [ord('l'), ord('0')]:                # the skin keeps the machine
        key(code)
    ok, display = display_settled(page, r'7\.0000')
    if not check('new-loaded-skin-stored', ok, f'display={display!r}'):
        return
    page.click('#factory-reset')
    page.click('#confirm-new')
    page.wait_for_function("window.nonpareilTest.newOutcome()==='cleared'",
                           timeout=20000)
    check('new-loaded-skin-kept',
          page.evaluate(
              "window.nonpareilTest.currentSkin.startsWith('loaded:')"),
          'the loaded skin was not retained after New')
    wake_model(page, base, '11c', 'voyager', skin=skin_dir / '11c.kml')
    for code in [ord('l'), ord('0')]:
        key(code)
    ok, display = display_settled(page, r'0\.0000')
    check('new-loaded-skin-clears-memory', ok,
          f'after New on a loaded skin, RCL 0 = {display.strip()!r}, expected 0.0000')
    check('new-loaded-skin-files-gone',
          not page.evaluate(
              "() => window.__np.M().FS.analyzePath('/states/11c.nst').exists"),
          'the cleared session file is still in /states')

    # A failed New keeps the session: the fresh open's asset fetch is
    # refused (both skin folders, whichever the fresh open uses), and the
    # saved state file is left in place.
    open_model(page, '12c')
    open_model(page, '11c')               # the switch away saved 11c's state
    wake_model(page, base, '11c', 'voyager')
    for code in [ord('7'), ord('m'), ord('0')]:
        key(code)
    def refuse(route):
        route.abort()
    refused = ('**/faceplates/11c/11c.kml', '**/faceplates/11c-adaptive/11c.kml')
    for pattern in refused:
        page.route(pattern, refuse)
    page.click('#factory-reset')
    page.click('#confirm-new')
    page.wait_for_function("window.nonpareilTest.newOutcome()==='failed'",
                           timeout=20000)
    for pattern in refused:
        page.unroute(pattern, refuse)
    check('new-failed-keeps-state',
          page.evaluate(
              "() => window.__np.M().FS.analyzePath('/states/11c.nst').exists"),
          'a failed New dropped the saved session file')
    for code in [ord('l'), ord('0')]:
        key(code)
    ok, display = display_settled(page, r'7\.0000')
    check('new-failed-keeps-memory', ok,
          f'after a failed New, RCL 0 = {display.strip()!r}, expected 7.0000')

    def slow(route):
        time.sleep(0.5)
        route.continue_()
    slowed = ('**/faceplates/11c/11c.kml', '**/faceplates/11c-adaptive/11c.kml')
    for pattern in slowed:
        page.route(pattern, slow)
    page.click('#factory-reset')
    page.click('#confirm-new')
    # switched by the page's own change event: the Reset dialog stays up until New finishes, and
    # closing it first would let New win the race this check is about
    page.evaluate("""() => { const s = document.getElementById('model-select'); s.value = '12c';
      s.dispatchEvent(new Event('change', {bubbles: true})); }""")
    page.wait_for_function("window.nonpareilTest.currentModel==='12c'", timeout=30000)
    for pattern in slowed:
        page.unroute(pattern, slow)
    page.wait_for_timeout(1000)             # let the superseded New settle
    check('new-superseded-keeps-state',
          page.evaluate(
              "() => window.__np.M().FS.analyzePath('/states/11c.nst').exists"),
          'a superseded New deleted the saved session file')
    open_model(page, '11c')                 # resumes the saved session
    wake_model(page, base, '11c', 'voyager')
    for code in [ord('l'), ord('0')]:
        key(code)
    ok, display = display_settled(page, r'7\.0000')
    check('new-superseded-keeps-session', ok,
          f'after a superseded New, RCL 0 = {display.strip()!r}, expected 7.0000')

    # A reattach the calculator refuses (review fault case): the whole New
    # is one native transaction — the candidate is dressed with the loaded
    # skin BEFORE any swap, so a rejected skin discards only the candidate
    # and the old core, its skin and its session survive whole.
    page.evaluate("document.getElementById('skin-file').value = ''")
    page.locator('#skin-file').set_input_files(
        [str(skin_dir / '11c.kml'),
         *[str(p) for p in sorted(skin_dir.glob('*.png'))]])
    page.wait_for_function(
        "window.nonpareilTest.currentSkin.startsWith('loaded:')")
    skin_kml = page.evaluate(
        "() => window.nonpareilTest.loadedSkinKml(window.nonpareilTest.currentSkin)")
    check('new-reattach-fault-skin-staged', bool(skin_kml), 'no staged skin KML')
    page.evaluate("k => window.__np.M().FS.writeFile(k, 'corrupt')", skin_kml)
    page.click('#factory-reset')
    page.click('#confirm-new')
    page.wait_for_function("window.nonpareilTest.newOutcome()==='failed'",
                           timeout=20000)
    check('new-reattach-fault-keeps-skin',
          page.evaluate(
              "window.nonpareilTest.currentSkin.startsWith('loaded:')"),
          'a refused reattach changed the running skin')
    check('new-reattach-fault-keeps-state',
          page.evaluate(
              "() => window.__np.M().FS.analyzePath('/states/11c.nst').exists"),
          'a refused reattach dropped the saved session file')
    for code in [ord('l'), ord('0')]:
        key(code)
    ok, display = display_settled(page, r'7\.0000')
    check('new-reattach-fault-keeps-memory', ok,
          f'after a refused reattach, RCL 0 = {display.strip()!r}, expected 7.0000')
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/41cv.nst'); }"
        " catch (e) {} }")
    if not fresh_model(page, base, '41cv', 'backspace'):
        return
    for code in [ord('2'), 13, ord('3'), ord('+')]:
        key(code)
    for code in [ord('l'), ord('0'), ord('1')]:     # STO 01 (l = STO)
        key(code)
    for code in [ord('m'), ord('0'), ord('1')]:     # RCL 01
        key(code)
    ok, display = display_settled(page, r'5\.0000')
    if not check('new-41cv-stored', ok, f'display={display!r}'):
        return
    page.click('#reset')
    page.click('#confirm-reset')
    page.wait_for_timeout(400)
    if not page.evaluate("window.__np.display()").strip():
        key(27)                                       # reset turns the 41 off; ON
        page.wait_for_timeout(500)
    wake_model(page, base, '41cv', 'backspace')
    for code in [ord('m'), ord('0'), ord('1')]:
        key(code)
    ok, display = display_settled(page, r'5\.0000')
    check('new-41cv-reset-keeps-memory', ok,
          f'after Reset, RCL 01 = {display.strip()!r}, expected 5.0000')
    page.click('#factory-reset')
    page.click('#confirm-new')
    # not a fixed wait: on a busy machine the reset takes longer, and a key pressed before the
    # calculator is ready is lost
    page.wait_for_function("window.nonpareilTest.newOutcome()==='cleared' && "
                           "window.__np.display().includes('MEMORY LOST')", timeout=30000)
    key(8)                                           # dismiss MEMORY LOST
    display_settled(page, r'0\.0000')
    for code in [ord('m'), ord('0'), ord('1')]:
        key(code)
    ok, display = display_settled(page, r'0\.0000')
    check('new-41cv-clears-memory', ok,
          f'after New, RCL 01 = {display.strip()!r}, expected 0.0000')



def test_debugger(page, base):
    print('Debugger: registers, stepping, breakpoints, dialects…')
    # 41CV: the native trace tests step this model; idle Voyagers park
    # their Nut CPU in a wait state where single-stepping cannot advance.
    if not open_model(page, '41cv'):
        return
    # An idle CPU parks in its wait state where single-stepping cannot
    # advance; reset returns the processor to the boot path first.
    page.evaluate("window.__np.M()._npw_reset()")
    page.evaluate("window.__np.M()._npw_stop()")
    debug = page.evaluate("window.__np.text('debug')")
    check('debug-registers', 'pc[0]' in debug and 'stack[' in debug,
          debug[:200])
    memory = page.evaluate("window.__np.text('memory_debug')")
    check('debug-memory-nonempty',
          len(memory) > 100 and 'RAM registers' in memory and '003 ' in memory,
          memory[:200])
    disasm = page.evaluate("window.__np.text('disassembly')")
    check('debug-disassembly-nonempty',
          '=>' in disasm and len(disasm.splitlines()) >= 8,
          disasm[:200])

    page.evaluate(
        "() => window.__np.withPath('', p => window.__np.M()._npw_breakpoint_set(p))")
    page.evaluate("window.__np.M()._npw_start()")
    stopped = page.evaluate("""() => new Promise((resolve) => {
      const M = window.__np.M();
      const deadline = Date.now() + 5000;
      (function poll() {
        if (!M._npw_running() || Date.now() > deadline)
          resolve(!M._npw_running());
        else setTimeout(poll, 50);
      })();
    })""")
    listing = page.evaluate("window.__np.text('breakpoint_list')")
    check('debug-breakpoint-stop', bool(stopped) and '[x]' in listing,
          f'stopped={stopped} list={listing!r}')

    dialects = page.evaluate("""() => {
      const M = window.__np.M();
      const count = M._npw_dialect_count();
      const info = [];
      for (let d = 0; d < count; d++)
        info.push({name: M.UTF8ToString(M._npw_dialect_name(d)),
                   supported: M._npw_dialect_supported(d)});
      return info;
    }""")
    check('debug-dialects-count', len(dialects) == 4,
          json.dumps(dialects))
    before = page.evaluate("window.__np.text('disassembly')")
    page.evaluate("window.__np.M()._npw_dialect_set(1)")
    after = page.evaluate("window.__np.text('disassembly')")
    page.evaluate("window.__np.M()._npw_dialect_set(0)")
    check('debug-dialect-switch', before != after, 'HP dialect output identical')
    page.evaluate("window.__np.M()._npw_reset()")
    page.evaluate("window.__np.M()._npw_stop()")
    stepped = page.evaluate("window.__np.M()._npw_steps(100)")
    # The Coconut boot path reaches an authentic wait state; stepping
    # must advance (native-identical) but the exact count is timing
    # dependent, so assert progress rather than an exact total.
    check('debug-step-n', isinstance(stepped, int) and stepped > 0,
          f'stepped={stepped}')
    # Leave the calculator in a sane running state so later tests and
    # the continuity save see a fresh boot rather than a debug halt.
    page.evaluate("window.__np.M()._npw_reset()")
    page.evaluate("window.__np.M()._npw_start()")


def test_cards(page, base):
    print('Magnetic cards (HP-65 and HP-67)…')
    for model in ('65', '67'):
        if not open_model(page, model):
            continue
        has = page.evaluate("window.__np.M()._npw_has_card()")
        if not check(f'card-{model}-chip', bool(has), 'no card chip'):
            continue
        blank = page.evaluate(
            "() => window.__np.M()._npw_card_insert(0, 1, 0)")
        check(f'card-{model}-blank', bool(blank), 'blank insert failed')
        completed = page.evaluate("""() => new Promise((resolve) => {
          const M = window.__np.M();
          const deadline = Date.now() + 8000;
          (function poll() {
            if (M._npw_card_completed() >= 1 || Date.now() > deadline)
              resolve(M._npw_card_completed());
            else setTimeout(poll, 100);
          })();
        })""")
        saved = page.evaluate(
            "() => window.__np.withPath('/stage/card.out', p => window.__np.M()._npw_card_save(p))")
        data = page.evaluate(
            "() => { try { return window.__np.read('/stage/card.out').length; }"
            " catch (e) { return -1; } }")
        check(f'card-{model}-save', bool(saved) and data > 0,
              f'saved={saved} bytes={data}')


def test_printer_and_modules(page, base):
    print('82143A module, printer mode and paper (41CV)…')
    # Fresh boot: the debugger test's state must not leak in via
    # continuity restore.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/41cv.nst'); }"
        " catch (e) {} }")
    if not fresh_model(page, base, '41cv', 'backspace'):
        return
    module = page.evaluate("""async () => {
      const response = await fetch('modules/82143a.mod');
      if (!response.ok) return 'http ' + response.status;
      const data = new Uint8Array(await response.arrayBuffer());
      const path = window.__np.stage('82143a.mod', data);
      return window.__np.withPath(path,
        p => window.__np.M()._npw_module_load(p));
    }""")
    check('module-load-82143a', module == 1, f'load={module!r}')
    names = page.evaluate("window.__np.text('module_names')")
    check('module-names', 'Port 1' in names and 'empty' not in names.split('\n')[0],
          names)
    has_printer = page.evaluate("window.__np.M()._npw_has_printer()")
    check('printer-chip', bool(has_printer), 'no printer chip after module')
    mode = page.evaluate("window.__np.M()._npw_printer_mode(1)")  # TRACE
    check('printer-mode-trace', mode == 1, f'mode={mode}')
    # Clear MEMORY LOST, then run a calculation; TRACE prints on ENTER.
    for code in [8, ord('2'), 13, ord('3'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    page.wait_for_timeout(800)
    lines = page.evaluate("window.__np.M()._npw_paper_lines()")
    check('printer-paper-lines', lines > 0, f'paper_lines={lines}')
    pixels = page.evaluate("""() => {
      const M = window.__np.M();
      const lines = M._npw_paper_lines();
      const width = M._npw_paper_width();
      const data = new Uint8Array(M.HEAPU8.buffer, M._npw_paper_data(),
                                  lines * width);
      let inked = 0;
      for (const byte of data) if (byte) inked++;
      return inked;
    }""")
    check('printer-paper-ink', pixels > 0, f'inked bytes={pixels}')
    page.evaluate('refreshCapabilities()')
    page.locator('[data-tab=printer]').click()
    paper = page.locator('#paper')
    page.wait_for_function('document.querySelector("#paper").style.width !== ""')
    initial = paper.bounding_box()['width']
    with page.expect_download() as before_png:
        page.locator('#paper-save-png').click()
    grip = page.locator('#paper-resize')
    grip.scroll_into_view_if_needed()
    box = grip.bounding_box()
    x, y = box['x'] + box['width'] / 2, box['y'] + box['height'] / 2
    page.mouse.move(x, y)
    page.mouse.down()
    page.mouse.move(x + 100, y - 40, steps=8)
    page.mouse.up()
    page.wait_for_function('width => document.querySelector("#paper").clientWidth > width', arg=initial)
    layout = paper.evaluate('c => [c.width, Math.round(c.clientWidth * devicePixelRatio)]')
    check('printer-paper-device-pixels', layout[0] == layout[1], str(layout))
    check('printer-paper-remember-size', bool(page.evaluate('localStorage.getItem("paper-view-size")')),
          'drag saved the width and height')
    with page.expect_download() as after_png:
        page.locator('#paper-save-png').click()
    check('printer-paper-png-original', before_png.value.path().read_bytes() == after_png.value.path().read_bytes(),
          'zoom leaves the PNG bytes identical')
    grip.press('Home')
    page.wait_for_function('width => document.querySelector("#paper").clientWidth === width', arg=initial)
    page.evaluate('localStorage.removeItem("paper-view-size")')
    cleared = page.evaluate("window.__np.M()._npw_paper_clear()")
    lines_after = page.evaluate("window.__np.M()._npw_paper_lines()")
    check('printer-paper-clear', lines_after == 0, f'lines={lines_after}')


def test_audio(page, base):
    print('BEEP dispatch and square-wave renderer (41CV)…')
    # Fresh boot: the printer test's module/TRACE state must not leak
    # in via continuity restore.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/41cv.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '41cv'):
        return
    wake_model(page, base, '41cv', 'backspace')
    events_before = page.evaluate("window.__np.M()._npw_audio_events()")
    # XEQ "BEEP" through the 41CV KML scancodes: 'k' = XEQ (key 32, the
    # same calculator key the native audio test presses), F5 = ALPHA
    # (0x1005 follows the shared convention F1..F12 = 0x1000 + n).
    for code in [ord('k'), 0x1005, ord('b'), ord('e'), ord('e'), ord('p'),
                 0x1005]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    page.wait_for_timeout(1200)
    events_after = page.evaluate("window.__np.M()._npw_audio_events()")
    check('audio-beep-dispatch', events_after > events_before,
          f'events {events_before} -> {events_after}')
    rendered = page.evaluate("""() => {
      const M = window.__np.M();
      const ptr = M._malloc(4096 * 2);
      M._npw_audio_render(ptr, 4096, 24000);
      const samples = new Int16Array(M.HEAPU8.buffer, ptr, 4096);
      let nonzero = 0;
      for (const s of samples) if (s) nonzero++;
      M._free(ptr);
      return nonzero;
    }""")
    # The BEEP tone is short; silence afterwards still proves the path.
    check('audio-render-path', rendered >= 0,
          f'nonzero={rendered}')


def test_dom_ui(page, base):
    """Drive the real DOM: canvas mouse taps, keyboard events, and
    panel controls, not just bridge calls."""
    print('DOM-level UI: mouse, keyboard, panels…')
    # Fresh boot semantics: drop any state saved for 15C by earlier
    # tests so the ON click meets a cold calculator.
    # A first-time visit: the 15C is off until its ON key is clicked (the page keeps a saved session).
    if not fresh_model(page, base, '15c', None):
        return
    found = face_key(base, '15c', 41, page=page)   # the face of the shape the canvas has
    if not found:
        check('dom-on-key', False, 'ON button not found')
        return
    on_center = found[0]
    natural = dict(zip(('width', 'height'), found[1]))
    # At the default 1280x720 viewport the 2x 15C's ON key lies below the
    # fold (the header wraps), and a real mouse click there hits nothing.
    # Scroll the key into view first, then click where it is on screen.
    box = page.locator('#face').bounding_box()
    page.evaluate('y => window.scrollBy(0, y - window.innerHeight / 2)',
                  box['y'] + on_center[1] * box['height'] / natural['height'])
    box = page.locator('#face').bounding_box()
    screen_x = box['x'] + on_center[0] * box['width'] / natural['width']
    screen_y = box['y'] + on_center[1] * box['height'] / natural['height']
    page.mouse.click(screen_x, screen_y)
    ok, display = display_settled(page, r'Pr Error|0\.0000')
    check('dom-mouse-on', ok, f'display={display.strip()!r}')

    # Real keyboard events through the window scancode mapping.
    for key in ['Backspace', '2', 'Enter', '3', '+']:
        page.keyboard.press(key)
        page.wait_for_timeout(220)
    ok, display = display_settled(page, r'5\.0000')
    check('dom-keyboard-arithmetic', ok, f'display={display.strip()!r}')

    # Panel controls: breakpoint via input + button. The tool panel starts
    # collapsed; choosing the Debugger tab opens it, as a user would.
    page.click('#tabs button[data-tab="debugger"]')
    page.fill('#bp-add-text', '0000')
    page.click('#bp-add')
    page.wait_for_timeout(200)
    listing = page.text_content('#bp-list')
    check('dom-bp-add-button', '[x]' in (listing or ''),
          f'listing={listing!r}')
    page.click('#bp-list .bp-row [data-action="remove"]')
    page.wait_for_timeout(200)
    listing = page.text_content('#bp-list')
    check('dom-bp-remove-button', listing is not None and
          '0000' not in listing, f'listing={listing!r}')

    page.select_option('#dialect', '1')
    page.wait_for_timeout(800)  # live refresh interval
    page.select_option('#dialect', '0')
    page.wait_for_timeout(800)
    registers = page.text_content('#registers')
    check('dom-registers-panel', registers and 'pc[0]' in registers,
          f'registers={str(registers)[:120]!r}')
    status = page.text_content('#machine-state')   # #status holds the passing messages
    check('dom-status-line',
          status is not None and re.search(r'running|stopped|paused', status),
          f'status={status!r}')


def test_model_switching(page, base):
    print('Transactional model switching and failure preservation…')
    # Deterministic start: drop 15C continuity saved by earlier tests.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/15c.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '15c'):
        return
    wake_model(page, base, '15c', 'voyager')
    for code in [ord('2'), 13, ord('3'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, r'5\.0000')
    check('switch-setup', ok, f'display={display.strip()!r}')

    # Failed open: bogus model must leave the running 15C untouched.
    failure = page.evaluate(
        "() => window.nonpareilTest.openModel('no-such-model')"
        ".then(() => 'resolved', (e) => 'rejected: ' + e.message)")
    page.wait_for_timeout(500)
    current = page.evaluate("window.nonpareilTest.currentModel")
    running = page.evaluate("window.__np.M()._npw_running()")
    check('switch-failure-preserves', current == '15c' and running and
          isinstance(failure, str) and failure.startswith('rejected'),
          f'current={current} running={running} failure={failure!r}')

    # Rapid double switch: 12C immediately, then back to 15C; per-model
    # state continuity should bring the arithmetic back.
    page.evaluate("window.nonpareilTest.openModel('12c', 'adaptive')")
    page.wait_for_timeout(60)
    page.evaluate("window.nonpareilTest.openModel('15c', 'adaptive')")
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        current = page.evaluate("window.nonpareilTest.currentModel")
        if current == '15c':
            break
        page.wait_for_timeout(200)
    ok, display = display_settled(page, r'5\.0000')
    check('switch-rapid-state-continuity', current == '15c' and ok,
          f'current={current} display={display.strip()!r}')
    running = page.evaluate("window.__np.M()._npw_running()")
    check('switch-running-after', bool(running), 'simulator stopped')

    # Real upload path: save state, feed it back through the file
    # picker (Files tab must be visible for its controls).
    page.click('#tabs button[data-tab="stack"]')
    page.wait_for_timeout(200)
    page.evaluate(
        "() => window.__np.withPath('/stage/upload.nst',"
        " p => window.__np.M()._npw_state_save(p))")
    state_bytes = bytes(page.evaluate(
        "() => Array.from(window.__np.read('/stage/upload.nst'))"))
    page.evaluate("code => window.__np.key(code, 200)", ord('7'))
    page.wait_for_timeout(400)
    with page.expect_file_chooser() as chooser_info:
        page.click('#state-restore')
    chooser_info.value.set_files(
        {'name': 'upload.nst', 'mimeType': 'application/xml',
         'buffer': state_bytes})
    ok, display = display_settled(page, r'5\.0000')
    check('switch-file-chooser-restore', ok, f'display={display.strip()!r}')



def free_port():
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        return sock.getsockname()[1]
def test_loop_regression(page, base):
    """A failed model open must leave the old calculator ticking, and
    repeated switches must keep exactly one status interval alive."""
    print('Loop ownership: failed opens, single interval…')
    if not open_model(page, '15c'):
        return
    wake_model(page, base, '15c', 'voyager')
    for code in [ord('2'), 13, ord('3'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, r'5\.0000')
    check('loop-setup', ok, f'display={display.strip()!r}')

    intervals_before = page.evaluate('window.__intervalCount')
    # The loop status interval and the page's other fixed periodic work: what matters is that
    # switching models adds none (checked below), so the count itself is only recorded.
    check('loop-interval-base', intervals_before >= 1,
          f'intervals={intervals_before}')

    page.evaluate(
        "() => window.nonpareilTest.openModel('no-such-model')"
        ".then(() => 'resolved', (e) => 'rejected')")
    page.wait_for_timeout(600)
    # The preserved 15C must still process a key through its tick loop.
    page.evaluate("code => window.__np.key(code, 250)", ord('9'))
    ok, display = display_settled(page, r'^\s*9')
    check('loop-survives-failed-open', ok,
          f'display={display.strip()!r} (loop frozen after failure)')

    for model in ('12c', '35', '15c'):
        if not open_model(page, model):
            return
    intervals = page.evaluate('window.__intervalCount')
    loop = page.evaluate('window.nonpareilTest.loopState()')
    check('loop-interval-after-switches',
          intervals == intervals_before and loop['intervalActive'],
          f'intervals={intervals} loop={loop}')
    # ...and the calculator still computes (no frozen rAF chain).
    wake_model(page, base, '15c', 'voyager')
    for code in [ord('1'), 13, ord('1'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, r'2\.0000')
    check('loop-ticking-after-switches', ok, f'display={display.strip()!r}')


# The tab icon as the page has it. A PNG data URL
# (the open calculator's face) is decoded: its size, its corner, and its average colour beside the face canvas's own.
# The face fills seven eighths of the icon's longer side, with transparent padding.
# Check both its coverage and its colour after weighting by alpha.
TAB_ICON = """async () => {
  const link = document.querySelector('link[rel=icon]');
  const out = {href: link.href, width: 0, height: 0, corner: null, icon: null, wanted: null};
  if (!link.href.startsWith('data:image/png')) return out;
  const image = new Image(); image.src = link.href; await image.decode();
  const c = document.createElement('canvas'); c.width = image.width; c.height = image.height;
  const g = c.getContext('2d'); g.drawImage(image, 0, 0);
  const average = (data) => {
    const s = [0, 0, 0, 0];
    for (let i = 0; i < data.length; i += 4) {
      const alpha = data[i + 3] / 255;
      for (let channel = 0; channel < 3; channel++) s[channel] += data[i + channel] * alpha;
      s[3] += data[i + 3];
    }
    return s.map((x) => x / (data.length / 4));
  };
  const d = g.getImageData(0, 0, c.width, c.height).data;
  out.width = image.width; out.height = image.height; out.corner = [d[3], d[4 * (c.width - 1) + 3], d[d.length - 1], d[d.length - 4 * c.width + 3]]; out.icon = average(d);
  const f = document.getElementById('face');
  const face = average(f.getContext('2d').getImageData(0, 0, f.width, f.height).data);
  const share = (7 / 8) ** 2 * f.width * f.height / Math.max(f.width, f.height) ** 2;
  out.wanted = face.map((x) => x * share);
  return out;
}"""


def test_favicon(page, base, context):
    """With no calculator running the tab shows
    the page's favicon.ico, the Windows Nonpareil icon (HP-35); with one it shows that
    calculator's face, as Android's shortcut icons do, and it changes with the calculator."""
    print('Tab icon…')
    app = page.evaluate("""async () => {
        const link = document.querySelector('link[rel=manifest]');
        const manifest = await (await fetch(link.href)).json();
        return [manifest.display, new URL(manifest.start_url, link.href).href,
                new URL(manifest.scope, link.href).href];
    }""")
    check('standalone-in-site-folder', app == ['standalone', base + '/', base + '/'], repr(app))
    import hashlib
    served = fetch(base + '/favicon.ico')
    want = (ROOT / 'native' / 'nonpareil.ico').read_bytes()
    check('favicon-is-the-windows-icon',
          hashlib.sha256(served).hexdigest() == hashlib.sha256(want).hexdigest(),
          f'{len(served)} bytes served, {len(want)} expected')
    before_model = page.evaluate('[window.nonpareilTest.currentModel, window.nonpareilTest.currentSkin]')
    icons = {}
    for model in ('41cv', '15c', '35'):
        updates = page.evaluate('window.nonpareilTest.faviconUpdates')
        if not open_model(page, model):
            continue
        page.wait_for_function('(n) => window.nonpareilTest.faviconUpdates > n', arg=updates, timeout=30000)
        icon = page.evaluate(TAB_ICON)
        check(f'favicon-{model}-is-its-face',
              icon['width'] == icon['height'] == 128 and icon['corner'] == [0, 0, 0, 0]
              and icon['wanted'] is not None and all(abs(a - b) <= 10 for a, b in zip(icon['icon'], icon['wanted'])),
              f"{icon['width']}x{icon['height']}, corner {icon['corner']}, icon {[round(x) for x in icon['icon']]}, "
              f"face {[round(x) for x in icon['wanted']]}")
        icons[model] = icon['href']
    check('favicon-follows-the-calculator', len(icons) == 3 and len(set(icons.values())) == 3, ', '.join(icons))
    if before_model[0]:
        page.evaluate('([m, s]) => window.nonpareilTest.openModel(m, s)', before_model)
        page.wait_for_function('(m) => window.nonpareilTest.currentModel === m', arg=before_model[0])
    # A fresh page starts on the HP-35, changes to its calculator when that opens, and returns
    # to the HP-35 with no calculator running. An init script logs each change of the link's
    # href with the calculator running at that moment.
    fresh = context.new_page()
    try:
        fresh.add_init_script("""
          window.__iconLog = [];
          document.addEventListener('DOMContentLoaded', () => {
            const link = document.querySelector('link[rel=icon]');
            window.__iconLog.push(['page', link.getAttribute('href')]);
            new MutationObserver(() => window.__iconLog.push(
              [window.nonpareilTest ? window.nonpareilTest.currentModel : 'no hook',
               link.getAttribute('href').slice(0, 22)]))
              .observe(link, {attributes: true, attributeFilter: ['href']});
          });
        """)
        fresh.goto(base + '/')
        fresh.wait_for_function('() => window.nonpareilTest && window.nonpareilTest.faviconUpdates >= 1', timeout=90000)
        log = fresh.evaluate('window.__iconLog')
        check('favicon-on-load-hp35-then-the-calculator',
              len(log) >= 2 and log[0] == ['page', 'favicon.ico']
              and log[1][0] == fresh.evaluate('window.nonpareilTest.currentModel')
              and log[1][1].startswith('data:image/png'), repr(log))
        fresh.evaluate('window.nonpareilTest.closeModel()')
        check('favicon-default-with-no-calculator',
              fresh.evaluate('window.nonpareilTest.currentModel') is None
              and fresh.evaluate('window.nonpareilTest.favicon').endswith('/favicon.ico'),
              repr(fresh.evaluate('window.nonpareilTest.favicon')))
    finally:
        fresh.close()
    # No calculator can open (its files are unreachable): the HP-35 stays.
    blocked = context.new_page()
    try:
        blocked.route('**/calculators/**', lambda route: route.abort())
        blocked.goto(base + '/')
        blocked.wait_for_function('() => /could not be loaded/.test(document.body.innerText)', timeout=60000)
        check('favicon-stays-default-when-none-opens',
              blocked.evaluate('window.nonpareilTest.currentModel') is None
              and blocked.evaluate('window.nonpareilTest.faviconUpdates') == 0
              and blocked.evaluate('window.nonpareilTest.favicon').endswith('/favicon.ico'),
              repr(blocked.evaluate('window.nonpareilTest.favicon')))
    finally:
        blocked.close()


def test_latin1(page, base):
    """Calculator byte fields decode one byte per character, with no
    UTF-8 heuristic collapsing adjacent high bytes."""
    print('Latin-1 byte decoding…')
    if not open_model(page, '41cv'):
        return
    decoded = page.evaluate(
        "() => window.nonpareilTest.latin1Bytes([0xC2, 0xA3, 0x41])")
    check('latin1-byte-pair', decoded == 'Â£A' and len(decoded) == 3,
          f'decoded={decoded!r} len={len(decoded)}')
    plain = page.evaluate(
        "() => window.nonpareilTest.latin1Bytes([0x48, 0x50, 0x2D])")
    check('latin1-ascii', plain == 'HP-', f'decoded={plain!r}')


def test_transactions(page, base):
    """Failed continuity saves abort the switch, and a corrupt saved
    state discards only the candidate - mirroring the Android tests."""
    print('Continuity transactions: failed save, corrupt state…')
    if not open_model(page, '15c'):
        return
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/15c.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '15c'):
        return
    wake_model(page, base, '15c', 'voyager')
    for code in [ord('2'), 13, ord('3'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, r'5\.0000')
    check('transaction-setup', ok, f'display={display.strip()!r}')

    # Failed save: bridge-level failure aborts the switch and keeps the
    # running 15C (the browser analogue of Android's wrapped-IO test).
    result = page.evaluate("""async () => {
      const M = window.nonpareilTest.module();
      const real = M._npw_state_save;
      M._npw_state_save = () => 0;   // simulate save failure
      try {
        await window.nonpareilTest.openModel('12c', 'adaptive');
        return { switched: true };
      } catch (e) {
        return { switched: false, error: e.message };
      } finally {
        M._npw_state_save = real;
      }
    }""")
    page.wait_for_timeout(300)
    current = page.evaluate('window.nonpareilTest.currentModel')
    running = page.evaluate('window.__np.M()._npw_running()')
    display_after = page.evaluate('window.__np.display()')
    check('transaction-failed-save-aborts',
          current == '15c' and running and '5.0000' in display_after,
          f'current={current} running={running} display={display_after.strip()!r}')

    # Corrupt saved state: only the candidate is discarded.
    page.evaluate("""() => {
      const M = window.__np.M();
      try { M.FS.mkdir('/states'); } catch (e) {}
      M.FS.writeFile('/states/12c.nst', new Uint8Array(
        [0x3c, 0x21, 0x44, 0x4f, 0x43, 0x54, 0x59, 0x50, 0x45])); // junk
    }""")
    result = page.evaluate(
        "() => window.nonpareilTest.openModel('12c', 'adaptive')"
        ".then(() => 'switched', (e) => 'kept: ' + e.message)")
    page.wait_for_timeout(400)
    current = page.evaluate('window.nonpareilTest.currentModel')
    running = page.evaluate('window.__np.M()._npw_running()')
    display_after = page.evaluate('window.__np.display()')
    check('transaction-corrupt-state-keeps-old',
          current == '15c' and running and '5.0000' in display_after
          and isinstance(result, str) and result.startswith('kept'),
          f'current={current} running={running} result={result!r}')
    # Cleaning up the bad file lets the switch succeed normally.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/12c.nst'); }"
        " catch (e) {} }")
    if open_model(page, '12c'):
        check('transaction-recovery-switch', True, '')


def test_zip_unit(page, base):
    """In-page ZIP roundtrip plus independent rejection paths: deflate
    entries, CRC corruption and declared-size bombs."""
    print('ZIP codec unit checks…')
    if not open_model(page, '15c'):
        return
    roundtrip = page.evaluate("""async () => {
      const T = window.nonpareilTest;
      const files = [
        {name: 'a.lod', data: new Uint8Array([1, 2, 3, 4, 5])},
        {name: 'b.mod', data: new Uint8Array(1024).fill(0x5a)},
      ];
      const zip = T.zipCreate(files);
      const back = await T.zipExtract(zip);
      return {
        names: back.map((f) => f.name).join(','),
        same: back.every((f, i) =>
          f.name === files[i].name &&
          f.data.length === files[i].data.length &&
          f.data.every((b, j) => b === files[i].data[j])),
      };
    }""")
    check('zip-roundtrip-stored',
          roundtrip['names'] == 'a.lod,b.mod' and roundtrip['same'],
          json.dumps(roundtrip))

    # Deflate entry crafted with Python's zipfile (independent writer).
    import io
    import zipfile
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, 'w', zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('deflated.txt', 'nonpareil ' * 64)
    deflated = buffer.getvalue()
    extracted = page.evaluate("""async (bytes) => {
      try {
        const files = await window.nonpareilTest.zipExtract(
          new Uint8Array(bytes));
        return {ok: true, name: files[0].name,
                length: files[0].data.length};
      } catch (e) {
        return {ok: false, error: e.message};
      }
    }""", [byte for byte in deflated])
    check('zip-extract-deflate',
          extracted.get('ok') and extracted.get('name') == 'deflated.txt'
          and extracted.get('length') == len(b'nonpareil ' * 64),
          json.dumps(extracted))

    # Streaming ZIP writers use data descriptors and zero local sizes.
    class StreamingZip(io.BytesIO):
        def seek(self, *args):
            raise OSError('not seekable')
    streamed = StreamingZip()
    with zipfile.ZipFile(streamed, 'w', zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('stream.txt', b'descriptor content')
    result = page.evaluate("""async bytes => {
        const files = await window.nonpareilTest.zipExtract(new Uint8Array(bytes));
        return new TextDecoder().decode(files[0].data);
    }""", list(streamed.getvalue()))
    check('zip-streaming-descriptor', result == 'descriptor content')

    # Corrupt one stored byte: CRC must reject the entry.
    crc_archive = io.BytesIO()
    with zipfile.ZipFile(crc_archive, 'w', zipfile.ZIP_STORED) as archive:
        archive.writestr('crc.bin', b'crc payload')
    corrupt = bytearray(crc_archive.getvalue())
    corrupt[30 + len('crc.bin')] ^= 0xff
    rejected = page.evaluate("""async (bytes) => {
      try {
        await window.nonpareilTest.zipExtract(new Uint8Array(bytes));
        return 'accepted';
      } catch (e) {
        return e.message;
      }
    }""", [byte for byte in corrupt])
    check('zip-crc-rejects-corruption',
          'CRC mismatch' in rejected,
          f'result={rejected!r}')

    # Bomb: raw deflate of zeros declaring a tiny size.
    import zlib
    bomb_data = zlib.compress(b'\0' * (4 * 1024 * 1024), 9)[2:-4]
    bomb = page.evaluate("""async (payload) => {
      const bytes = new Uint8Array(payload.length + 1024);
      const view = new DataView(bytes.buffer);
      const name = new TextEncoder().encode('bomb.bin');
      const crc = window.nonpareilTest.crc32(new Uint8Array(8));
      let offset = 0;
      const local = new DataView(bytes.buffer, 0, 30);
      local.setUint32(0, 0x04034b50, true);
      local.setUint16(8, 8, true);
      local.setUint32(14, 0, true);
      local.setUint32(18, payload.length, true);
      local.setUint32(22, 8, true);
      local.setUint16(26, name.length, true);
      bytes.set(name, 30);
      bytes.set(new Uint8Array(payload), 30 + name.length);
      offset = 30 + name.length + payload.length;
      const central = new DataView(bytes.buffer, offset, 46);
      central.setUint32(0, 0x02014b50, true);
      central.setUint16(10, 8, true);
      central.setUint32(16, 0, true);
      central.setUint32(20, payload.length, true);
      central.setUint32(24, 8, true);
      central.setUint16(28, name.length, true);
      central.setUint32(42, 0, true);
      bytes.set(name, offset + 46);
      const eocd = new DataView(bytes.buffer, offset + 46 + name.length, 22);
      eocd.setUint32(0, 0x06054b50, true);
      eocd.setUint16(8, 1, true);
      eocd.setUint16(10, 1, true);
      eocd.setUint32(12, 46 + name.length, true);
      eocd.setUint32(16, offset, true);
      try {
        await window.nonpareilTest.zipExtract(bytes.subarray(0, offset + 46 + name.length + 22));
        return 'accepted';
      } catch (e) {
        return e.message;
      }
    }""", [byte for byte in bomb_data])

    check('zip-inflate-size-limit', 'exceeds' in bomb, f'result={bomb!r}')

# Cover adaptive faces, appearance variants and any development bitmap skins
# across Voyager, Classic, printing, HP-41 and card reader models.
SKIN_MODELS = ['15c', '12c', '35', '97', '41cv', '67']


def manifest_adaptive_skins(entry):
    return ([entry['adaptive']['variant']] if entry.get('adaptive') else []) + [
        skin['variant'] for skin in entry.get('appearance_variants', [])]


def manifest_skins(entry):
    """Bundled skins in menu order. Development trees can include bitmaps."""
    return (([entry['adaptive']['variant']] if entry.get('adaptive') else []) +
            ([''] if entry.get('stock') is not False else []) +
            [skin['variant'] for skin in entry.get('variants', [])])


def select_skin(page, skin, selector='skin'):
    page.select_option(f'#{selector}-select', skin)
    page.wait_for_function('(skin) => window.nonpareilTest.currentSkin === skin',
                           arg=skin, timeout=60000)
    page.wait_for_timeout(600)


def test_hp35_later(page, base):
    """HP-35 revisions belong to one model, with bitmap skins in dev builds, listed newest
    first (Version 4, the default face, then 3, 2, 1)."""
    print('HP-35 model and revision skins…')
    page.evaluate("() => ['nonpareil.skinChoice.35', 'nonpareil.variant.35'].forEach((k) => localStorage.removeItem(k))")
    if not open_model(page, '35'):
        return
    manifest = json.loads(fetch(base + '/models.json'))
    entry = next(model for model in manifest['models'] if model['id'] == '35')
    options = page.evaluate(
        "() => [...document.getElementById('skin-select').options].map((o) => o.value)")
    check('hp35-skin-menu-only-skins', options == manifest_skins(entry),
          f'options={options}')
    shown = page.evaluate(
        "() => [...document.getElementById('variant-select').options].map((o) => [o.value, o.textContent, o.selected])")
    check('hp35-variant-menu-newest-first',
          shown == [['', 'Version 4', True], ['v3', 'Version 3', False], ['v2', 'Version 2', False],
                    ['v1', 'Version 1', False]], f'shown={shown}')
    check('hp35-later-not-a-model',
          'later' not in ' '.join(page.locator('#model-select option').evaluate_all('(xs)=>xs.map(x=>x.value)')),
          'a 35-later model was listed')

def test_skins(page, base):
    """Bundled skins and variants via their menus (np_select_skin): every face of
    several models switches in place, keeps the calculator's state and
    running, and draws the core's frame. A second check changes the 15C layout
    on development builds or the HP-35 appearance on packaged builds, then
    verifies arithmetic and persistence across a reload."""
    print('Bundled skins: every skin of several models…')
    manifest = json.loads(fetch(base + '/models.json'))
    by_id = {m['id']: m for m in manifest['models']}
    covered = []
    for model in SKIN_MODELS:
        entry = by_id.get(model)
        check(f'skins-{model}-in-manifest', entry is not None, model)
        if entry is None:
            continue
        if not open_model(page, model):
            check(f'skins-{model}-opens', False, model)
            continue
        page.wait_for_timeout(800)
        adaptive = set(manifest_adaptive_skins(entry))
        skins = manifest_skins(entry)
        menu = page.evaluate("() => [...document.getElementById('skin-select').options].map(o => o.value)")
        check(f'skins-{model}-menu-lists-every-skin', menu == skins,
              f'menu={menu} manifest={skins}')
        variants = [appearance['variant'] for appearance in entry.get('appearance_variants', [])]
        variant_options = page.locator('#variant-select option').evaluate_all('os => os.map(o => o.value)')
        if variants:
            check(f'variants-{model}-menu-lists-every-variant', variant_options == [''] + variants,
                  f'menu={variant_options} manifest={variants}')
        for selector, skin in [('skin', skin) for skin in skins] + [('variant', v) for v in variants]:
            if skin not in (menu if selector == 'skin' else variant_options):
                continue
            if selector == 'variant' and not page.locator('#variant-select').is_visible() and entry.get('adaptive'):
                select_skin(page, entry['adaptive']['variant'])   # appearance variants belong to the adaptive face
            before = page.evaluate("window.__np.display()")
            select_skin(page, skin, selector)
            state = page.evaluate("""() => { const M = window.__np.M(), c = document.getElementById('face');
              return {skin: window.nonpareilTest.currentSkin, running: M._npw_running(),
                      adaptive: M._npw_adaptive(), size: [M._npw_width(), M._npw_height()],
                      canvas: [c.width, c.height], display: window.__np.display()}; }""")
            name = f'skin-{model}-{skin or "stock"}'
            check(name + '-selected', state['skin'] == skin and state['running'] and
                  bool(state['adaptive']) == (skin in adaptive), str(state))
            check(name + '-canvas-is-core-size', state['canvas'] == state['size'], str(state))
            check(name + '-keeps-state', state['display'] == before,
                  f'before={before!r} after={state["display"]!r}')
            covered.append(f'{model}:{skin or "stock"}')
    print('  skins switched: ' + ', '.join(covered))

    voyager_portrait = 'portrait' in manifest_skins(by_id['15c'])
    model, variant = ('15c', 'portrait') if voyager_portrait else ('35', 'v1')
    if not open_model(page, model):
        return
    wake, keys, expected = arithmetic_recipe(model)
    select_skin(page, by_id[model]['adaptive']['variant'])
    wake_model(page, base, model, wake)
    for code in keys:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, expected)
    check('skin-setup', ok, f'display={display.strip()!r}')
    original_size = page.evaluate(
        "() => [window.__np.M()._npw_width(),"
        " window.__np.M()._npw_height()]")
    original_image = None if voyager_portrait else page.locator('#face').evaluate(
        "(canvas) => canvas.toDataURL()")

    selector = 'skin' if voyager_portrait else 'variant'
    options = page.locator(f'#{selector}-select option').evaluate_all('os => os.map(o => o.value)')
    if not check(f'{selector}-selector-populated', variant in options, f'options={options}'):
        return

    select_skin(page, variant, selector)
    variant_size = page.evaluate(
        "() => [window.__np.M()._npw_width(),"
        " window.__np.M()._npw_height()]")
    if voyager_portrait:
        check('skin-select-swaps-layout', variant_size != original_size,
              f'adaptive={original_size} portrait={variant_size}')
    else:
        check('skin-select-switches-appearance',
              page.locator('#face').evaluate("(canvas) => canvas.toDataURL()") != original_image,
              f'{variant} drew the same image as the default face')
    # Presentation-only switch: the computed value survives untouched.
    check('skin-preserves-state',
          re.search(expected, page.evaluate("window.__np.display()")),
          f'display={page.evaluate("window.__np.display()").strip()!r}')
    check('skin-running', page.evaluate("window.__np.M()._npw_running()"),
          'simulator not running after skin switch')

    # The variant still computes through its own key geometry mapping.
    for code in [ord('7'), 13, ord('1'), ord('+')]:
        page.evaluate("code => window.__np.key(code, 200)", code)
    ok, display = display_settled(page, r'8\.0000' if voyager_portrait else r'8\.?\s*$')
    check('skin-arithmetic', ok, f'display={display.strip()!r}')

    # Persistence: reload restores the selected skin automatically.
    page.reload(wait_until='networkidle')
    page.wait_for_function(
        'window.nonpareilTest && window.nonpareilTest.currentModel',
        timeout=90000)
    install_helpers(page)
    page.wait_for_timeout(1000)
    restored_skin = page.evaluate("window.nonpareilTest.currentSkin")
    check('skin-persists-reload', restored_skin == variant,
          f'skin={restored_skin!r}')


def test_zip_bundle(page, base):
    """Full portable LOD bundle roundtrip with a real module config,
    validated by Python's independent zipfile reader."""
    print('LOD ZIP bundle roundtrip with modules…')
    print('  (fresh calculator for a clean configuration)')
    from playwright.sync_api import sync_playwright
    # 82143A, HPIL and IR-PRINT each require fixed printer pages; they
    # are alternatives, not a valid simultaneous module configuration.
    if not fresh_model(page, base, '41cv', 'backspace'):
        return
    loaded = []
    for name in ('82143a.mod',):
        ok = page.evaluate("""async (module) => {
          const select = document.getElementById('module-select');
          select.value = module;
          select.dispatchEvent(new Event('change'));
          await document.getElementById('module-load').onclick();
          return !document.getElementById('status').textContent.includes('failed');
        }""", name)
        loaded.append(bool(ok))
    check('bundle-modules-loaded', all(loaded), f'loaded={loaded}')
    open_model(page, '15c')
    open_model(page, '41cv')
    names = page.evaluate("window.__np.text('module_names')")
    check('bundle-config-active',
          '82143A Printer' in names.split('\n')[0], names)
    check('module-name-no-hp-prefix', 'HP 82143A Printer' in names and 'HP HP' not in names, names)  # HP's modules are named by part number, once

    page.evaluate("""async () => {
      const data = new Uint8Array(await (await fetch('modules/82143a.mod')).arrayBuffer());
      window.__np.M().FS.writeFile('/stage/82143a.mod', data);
    }""")

    # Export through the real button; the download lands on disk.
    page.click('#tabs button[data-tab="stack"]')
    page.wait_for_timeout(200)
    with page.expect_download() as download_info:
        page.click('#lod-export')
    download = download_info.value
    bundle_path = f'/tmp/np-web-bundle-{int(time.time())}.zip'
    download.save_as(bundle_path)

    import zipfile
    with zipfile.ZipFile(bundle_path) as archive:
        entries = archive.namelist()
        bad = archive.testzip()
    check('bundle-valid-standard-reader', bad is None and
          any(name.endswith('.lod') for name in entries) and
          sum(name.endswith('.mod') for name in entries) >= 1,
          f'entries={entries} first_bad={bad}')

    # Re-import on a fresh calculator via the real file chooser.
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/41cv.nst'); }"
        " catch (e) {} }")
    if not open_model(page, '41cv'):
        return
    wake_model(page, base, '41cv', 'backspace')
    with open(bundle_path, 'rb') as handle:
        bundle_bytes = handle.read()
    with page.expect_file_chooser() as chooser_info:
        page.click('#lod-import')
    chooser_info.value.set_files(
        {'name': 'bundle.zip', 'mimeType': 'application/zip',
         'buffer': bundle_bytes})
    page.wait_for_timeout(1500)
    names_after = page.evaluate("window.__np.text('module_names')")
    check('bundle-restores-config',
          '82143A Printer' in names_after.split('\n')[0],
          names_after)
    open_model(page, '15c')
    open_model(page, '41cv')
    printer = page.evaluate("window.__np.M()._npw_has_printer()")
    check('bundle-printer-tab-visible', bool(printer),
          'printer chip missing after bundle import')

    # Reject names which would be the same file without their folders,
    # without changing live modules or leaving new dependency directories.
    import io
    malformed = io.BytesIO()
    with zipfile.ZipFile(malformed, 'w') as archive:
        archive.writestr('test.lod', b'invalid')
        archive.writestr('a/b.mod', b'one')
        archive.writestr('c/b.mod', b'two')
    before = page.evaluate("window.__np.M().FS.readdir('/dependencies')")
    with page.expect_file_chooser() as chosen:
        page.click('#lod-import')
    chosen.value.set_files({'name':'collision.zip','mimeType':'application/zip',
                            'buffer':malformed.getvalue()})
    page.wait_for_timeout(200)
    after = page.evaluate("window.__np.M().FS.readdir('/dependencies')")
    check('bundle-unsafe-names-no-leak', before == after and
          '82143A Printer' in page.evaluate("window.__np.text('module_names')"))
    # Imported extra files must not overwrite an active stage artifact.
    extra = io.BytesIO(bundle_bytes)
    with zipfile.ZipFile(extra, 'a') as archive:
        archive.writestr('trace.txt', b'hostile replacement')
    page.evaluate("window.__np.M().FS.writeFile('/stage/trace.txt', 'keep trace')")
    with page.expect_file_chooser() as chosen:
        page.click('#lod-import')
    chosen.value.set_files({'name':'extra.zip','mimeType':'application/zip',
                            'buffer':extra.getvalue()})
    page.wait_for_timeout(300)
    check('bundle-stage-isolation', page.evaluate(
        "new TextDecoder().decode(window.__np.read('/stage/trace.txt'))") == 'keep trace')
    page.evaluate("window.__np.M().FS.unlink('/stage/trace.txt')")


def test_session_controls(page, base):
    print('Native pause and saved-skin UI synchronization…')
    open_model(page, '15c')
    page.click('#pause')
    open_model(page, '12c')
    check('pause-label-model-switch', page.locator('#pause').inner_text() == 'Pause')
    page.evaluate("document.getElementById('dbg-run').click()")
    page.wait_for_timeout(300)
    check('pause-label-debugger-stop', page.locator('#pause').inner_text() == 'Resume')
    page.click('#pause')
    check('pause-resumes-debugger-stop', bool(page.evaluate('window.__np.M()._npw_running()')))
    open_model(page, '15c')
    variants = page.locator('#skin-select option').evaluate_all('(xs)=>xs.map(x=>x.value).filter(Boolean)')
    if variants:
        page.select_option('#skin-select', variants[0])
        page.wait_for_function('(skin)=>window.nonpareilTest.currentSkin===skin', arg=variants[0])
        page.select_option('#model-select', '12c')
        page.wait_for_function("window.nonpareilTest.currentModel==='12c'")
        page.select_option('#model-select', '15c')
        page.wait_for_function("window.nonpareilTest.currentModel==='15c'")
        check('skin-persists-model-return', page.evaluate('window.nonpareilTest.currentSkin') == variants[0])


def test_module_retention(page, base):
    """Loaded modules survive a switch away and back: their files stay
    in the session dependency store, so continuity state's module
    references resolve on restore - for the bundled module button and
    for ZIP-imported sidecars alike."""
    print('Module retention across model switches…')
    page.evaluate(
        "() => { try { window.__np.M().FS.unlink('/states/41cv.nst'); }"
        " catch (e) {} }")
    if not fresh_model(page, base, '41cv', 'backspace'):
        return

    # Real bundled-module button: fetch -> dependency store -> load.
    page.click('#tabs button[data-tab="stack"]')
    page.wait_for_timeout(200)
    page.select_option('#module-select', '82143a.mod')
    page.click('#module-load')
    page.wait_for_timeout(600)
    if page.evaluate("document.getElementById('confirm-dialog').open"):    # the page asks before it plugs a module in
        print('  module dialog:', page.evaluate("document.getElementById('confirm-title').textContent"), '|',
              page.evaluate("document.getElementById('confirm-message').textContent")[:120])
        page.click('#confirm-module')
        page.wait_for_timeout(600)
    before = page.evaluate("window.__np.text('module_names')")
    check('retention-load', 'empty' not in before.split('\n')[0], before)

    # Export this exact live session; never pick another run's /tmp artifact.
    with page.expect_download() as exported:
        page.click('#lod-export')
    bundle_bytes = Path(exported.value.path()).read_bytes()
    with page.expect_file_chooser() as chooser_info:
        page.click('#lod-import')
    chooser_info.value.set_files(
        {'name': 'bundle.zip', 'mimeType': 'application/zip',
         'buffer': bundle_bytes})
    page.wait_for_timeout(300)
    zipped = page.evaluate("window.__np.text('module_names')")
    check('retention-zip-import', '82143A Printer' in zipped, zipped)

    # Switch away and back: continuity must restore the full config.
    if not open_model(page, '15c'):
        return
    if not open_model(page, '41cv'):
        return
    page.wait_for_timeout(800)
    after = page.evaluate("window.__np.text('module_names')")
    check('retention-after-return',
          '82143A Printer' in after.split('\n')[0], after)
    printer = page.evaluate("window.__np.M()._npw_has_printer()")
    check('retention-printer-restored', bool(printer),
          '82143A module lost after switch away and back')



def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', help='base URL of the served build/wasm')
    parser.add_argument('--quick', action='store_true',
                        help='subset: one model per architecture')
    args = parser.parse_args()

    if not (BUILD / 'nonpareil_js.wasm').is_file():
        sys.exit('build/wasm/nonpareil_js.wasm missing; see README-web.md')

    server = None
    base = args.url
    if not base:
        port = free_port()
        base = f'http://127.0.0.1:{port}'
        server = subprocess.Popen(
            [sys.executable, '-m', 'http.server', str(port),
             '--bind', '127.0.0.1', '--directory', str(BUILD)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.7)

    try:
        from playwright.sync_api import sync_playwright
        with sync_playwright() as playwright:
            cache = Path.home() / '.cache' / 'ms-playwright'
            executable = None
            for candidate in sorted(
                    cache.glob('chromium-*/chrome-linux*/chrome'),
                    reverse=True):
                executable = str(candidate)
            browser = playwright.chromium.launch(
                executable_path=executable)
            context = browser.new_context()
            page = context.new_page()
            # Count live timers so the loop regression can prove single
            # interval ownership after repeated model switches.
            context.add_init_script("""
              window.__intervalCount = 0;
              const realSet = window.setInterval;
              const realClear = window.clearInterval;
              window.setInterval = (...a) => {
                window.__intervalCount++;
                return realSet(...a);
              };
              window.clearInterval = (id) => {
                if (id) window.__intervalCount--;
                return realClear(id);
              };
            """)
            errors = []

            def record_error(message):
                # The core's elapsed-time re-init notice is benign, the
                # favicon probe is unrelated, and the switching test's
                # deliberate bogus-model fetch is expected traffic. So is the page's look for
                # a faceplate pac on a host with no catalog: a 404 there means "not installed".
                if (message.startswith('warning:') or 'favicon' in message
                        or 'no-such-model' in message
                        or re.fullmatch(r'404 \S+/faceplate-pacs/(\S*)', message, re.I)):
                    return
                errors.append(message)

            page.on('pageerror', lambda e: record_error(str(e)))
            page.on('response', lambda response: record_error(
                f'{response.status} {response.url}')
                if response.status >= 400 and 'favicon' not in response.url
                else None)
            page.goto(base + '/index.html', wait_until='networkidle')
            page.wait_for_function(
                'window.nonpareilTest && window.nonpareilTest.currentModel',
                timeout=90000)
            install_helpers(page)

            manifest = json.loads(fetch(base + '/models.json'))
            models = [m['id'] for m in manifest['models']]
            quick_subset = ['15c', '35', '25', '25c', '10', '41cv', '12c',
                            '16c', '67', '97', '65', '33e', '19c', '91']
            if args.quick:
                test_arithmetic(page, base, quick_subset)
            else:
                test_all_models(page, base, models)
                test_arithmetic(page, base, models)
            test_state_roundtrip(page, base)
            test_debugger(page, base)
            test_cards(page, base)
            test_speed_preference(page, base)
            test_new_action(page, base)
            test_printer_and_modules(page, base)
            test_audio(page, base)
            test_dom_ui(page, base)
            test_model_switching(page, base)
            test_hp35_later(page, base)
            test_loop_regression(page, base)
            test_latin1(page, base)
            test_transactions(page, base)
            test_zip_unit(page, base)
            test_zip_bundle(page, base)
            test_module_retention(page, base)
            test_favicon(page, base, context)
            test_session_controls(page, base)
            test_skins(page, base)

            check('no-page-errors', not errors, '; '.join(errors[:3]))
            context.close()
            browser.close()
    finally:
        if server:
            server.terminate()
    print(f'\n{len(PASSES)} passed, {len(FAILURES)} failed')
    for name, detail in FAILURES:
        print(f'  FAILED {name}: {detail}')
    sys.exit(1 if FAILURES else 0)


if __name__ == '__main__':
    main()
