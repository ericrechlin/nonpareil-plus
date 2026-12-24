# SPDX-License-Identifier: GPL-2.0-or-later
"""The Android app's 0.14 chrome for the installed-APK harnesses.

Since 0.14 the app has no title bar and no action-bar overflow
("More options"). Since 0.16 it has one menu, the left drawer,
opened by the three-dot button at the upper left (content description
"Menu"), the hardware menu key or an edge swipe. The drawer lists every item
under its section heading (CALCULATOR, EDIT, VIEW, ...); a ticked item reads
"Title  \u2713". Its header names the calculator ("Nonpareil+ - HP-15C") and its
skin ("Skin: Vertical"). The old "Registers and disassembly" dialog is the
debugger page (View > Show debugger), which shows the same report.

A harness exec()s this file into its own globals after defining run, shell,
nodes, bounds, tap, find, click, shot, pkg, root and the global ``cache``:

    exec(compile((root/'tools/android_chrome.py').read_text(),'android_chrome','exec'),globals())
"""
import re as _re
import time as _time

# The menu model (MainActivity.MENU): which section holds each item. Read from
# the source so a renamed or moved item needs no harness change.
_SOURCE = (root/'android/app/src/main/java/org/nonpareil/plus/MainActivity.java').read_text()
MENU_SECTIONS = _re.search(r'SECTIONS=\{"",([^}]*)\}', _SOURCE).group(1).replace('"', '').split(',')
_GROUPS = {'G_CALC': 1, 'G_EDIT': 2, 'G_VIEW': 3, 'G_CARDS': 4, 'G_DEBUG': 5, 'G_HP41': 6, 'G_IO': 7, 'G_HELP': 8,
           'G_PREF': 3, 'G_RESET': 2}
SECTION_OF = {title: MENU_SECTIONS[_GROUPS[group]-1]
              for group, _, title in _re.findall(r'\{(G_[A-Z0-9]+),(\d+),"([^"]+)"\}', _SOURCE)}
assert 'Choose calculator…' in SECTION_OF and 'Show debugger' in SECTION_OF, 'MainActivity.MENU not found'
# Labels these harnesses were written against, and the current ones.
MENU_LABELS = {'Pause / Resume': 'Pause', 'Edit CPU and chip registers': 'Registers',
               'Configure HP-41 modules': 'HP-41 modules', 'Load HP-41 module': 'HP-41 modules'}


def _drawer_scroll():
    """Scroll the drawer's list (the scroll view at the left, narrower than the
    screen; the debugger page's own scroll view may lie under it)."""
    ns = nodes()
    width = max(bounds(n)[2] for n in ns)
    lists = [n for n in ns if n.get('scrollable') == 'true' and bounds(n)[0] <= 2 and bounds(n)[2] < width*0.95]
    if not lists:
        return False
    x, y, r, b = bounds(lists[0])
    shell('input', 'swipe', (x+r)//2, int(y+(b-y)*.75), (x+r)//2, int(y+(b-y)*.25), 600)
    _time.sleep(.4)
    return True


def _menu_scroll():
    """Scroll an open list (a popup's or a dialog's)."""
    ns = nodes()
    n = next((n for n in ns if n.get('scrollable') == 'true' and n.get('class') == 'android.widget.ListView'),
             next((n for n in ns if n.get('scrollable') == 'true'), None))
    if n is None:
        return False
    x, y, r, b = bounds(n)
    shell('input', 'swipe', (x+r)//2, int(y+(b-y)*.75), (x+r)//2, int(y+(b-y)*.25), 600)
    _time.sleep(.3)
    return True


def _drawer_rows():
    """The drawer's own rows: with the side pane open the pane's
    text rows sit behind the drawer, so keep only nodes inside the drawer's
    scroll view when one is on screen."""
    ns = nodes()
    plain = [n for n in ns if n.get('package') == pkg and n.get('text')]
    width = max(bounds(v)[2] for v in ns)
    lists = [n for n in ns if n.get('scrollable') == 'true' and bounds(n)[0] <= 2 and bounds(n)[2] < width*0.95]
    if not lists: return plain
    x0, y0, x1, y1 = bounds(lists[0])
    inside = [n for n in plain if x0 <= bounds(n)[0] and bounds(n)[2] <= x1 and y0 <= bounds(n)[1] and bounds(n)[3] <= y1]
    return inside or plain


def _drawer_to_top():
    """Scroll the drawer back to its top (the scroll position survives
    refresh() now in-place submenu expansion, and a search
    that only scrolls down would otherwise miss top-of-list rows)."""
    global cache
    for _ in range(10):
        cache = None
        rows = [t for _, t in _drawer_rows_flat()]
        if not rows or any('Choose calculator…' in t for t in rows): return
        lists = [n for n in nodes() if n.get('scrollable') == 'true' and bounds(n)[0] <= 2]
        if not lists: return
        x, y, r, b = bounds(lists[0])
        shell('input', 'swipe', (x+r)//2, int(y+(b-y)*.15), (x+r)//2, int(y+(b-y)*.85), 300)
        _time.sleep(.3)
    cache = None


def _open_drawer():
    """Open the drawer with the three-dot menu button; returns once its header shows."""
    global cache
    _time.sleep(.5); cache = None
    click('Menu')
    for _ in range(15):
        _time.sleep(.3); cache = None
        if any(n.get('text', '').startswith('Nonpareil+ - HP-') for n in nodes()):
            return
    shot('menu-failure')
    raise AssertionError('The menu button did not open the drawer')


def _drawer_rows_flat():
    """Drawer rows stripped of the submenu indentation."""
    return [(n, n.get('text', '').strip()) for n in _drawer_rows()]


def _expand_drawer_submenus():
    """Open each still-collapsed submenu row in place (one tap per fresh
    dump: expansion re-lays-out the drawer, so bounds taken earlier would
    land on other rows); the drawer has no popup stack, so View >
    Preferences and Edit > Reset expand inline."""
    global cache
    for _ in range(6):
        row = next((n for n, t in _drawer_rows_flat() if t.endswith('  \u25b8')), None)
        if row is None: return
        x, y, r, b = bounds(row); tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
def _dismiss_keyboard():
    """Close the soft keyboard only when it is up (a keyboard left by host
    keys covers the drawer rows below the fold); ESC alone would navigate."""
    global cache
    shown = 'mInputShown=true' in shell('dumpsys', 'input_method')
    if shown:
        shell('input', 'keyevent', '111'); _time.sleep(.4); cache = None


def menu(label):
    """Choose a menu item: the menu button, then the item's drawer row
    (submenu rows expand in place first)."""
    global cache
    assert label != 'Registers and disassembly', 'Use inspector_text()/leave_inspector() (debugger page)'
    label = MENU_LABELS.get(label, label)
    _dismiss_keyboard()
    _open_drawer()
    _drawer_to_top()
    _expand_drawer_submenus()
    last = None
    for _ in range(12):
        row = next((n for n, t in _drawer_rows_flat() if t.split('  ')[0] == label), None)
        if row is not None:
            x, y, r, b = bounds(row); tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
            return
        texts = [t for _, t in _drawer_rows_flat()]
        if texts == last or not _drawer_scroll():
            _drawer_to_top()   # the row may sit above the current scroll
            row = next((n for n, t in _drawer_rows_flat() if t.split('  ')[0] == label), None)
            if row is not None:
                x, y, r, b = bounds(row); tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
                return
            break
        last = texts; cache = None
        _expand_drawer_submenus()
    shot('menu-failure')
    rows = [t for _, t in _drawer_rows_flat()]
    shell('input', 'keyevent', 'KEYCODE_BACK'); _time.sleep(.3); cache = None
    raise AssertionError('Menu absent '+label+' '+str(rows))


def _collect_menu():
    """One drawer pass collecting every visible entry; the drawer is left open."""
    seen, last = set(), None
    for _ in range(12):
        _expand_drawer_submenus()
        texts = [t for _, t in _drawer_rows_flat()]
        seen.update(t.split('  ')[0] for t in texts)
        if texts == last or not _drawer_scroll():
            _drawer_to_top()   # collect once more from the top: the scroll
            for _ in range(12):   # may have skipped a section on the way down
                texts = [t for _, t in _drawer_rows_flat()]
                seen.update(t.split('  ')[0] for t in texts)
                if texts == last or not _drawer_scroll(): break
                last = texts; cache = None
            break
        last = texts; cache = None
    return seen


def all_menu():
    """Every visible menu entry (ticks removed) and the section names, from
    the drawer, with submenu rows expanded. Three passes: the
    emulator's dumps are flaky under this host's load, and a pass can miss
    rows; the union of three passes is stable."""
    global cache
    _dismiss_keyboard()
    seen = set()
    for _ in range(3):
        _open_drawer()
        _drawer_to_top()
        seen |= _collect_menu()
        shell('input', 'keyevent', 'KEYCODE_BACK'); _time.sleep(.5); cache = None
    upper = {s.upper(): s for s in MENU_SECTIONS}
    return {upper.get(t, t) for t in seen}


_inspector_opened = False


def _debugger_shown():
    text=' '.join(n.get('text', '') for n in nodes())
    return '[DISASSEMBLY]' in text or '[Disassembly] from pc' in text

def inspector_text():
    """The register and disassembly report: the debugger screen's text. Opens
    the page unless it is shown; now the raw register
    report (X ... (register 0x003) lines) lives behind 'Show raw register
    report' on the debugger's Registers tab."""
    global cache, _inspector_opened
    cache = None
    _inspector_opened = not _debugger_shown()
    if _inspector_opened:
        menu('Show debugger')
    _time.sleep(.4); cache = None
    text = ''
    for attempt in range(12):
        _time.sleep(.5); cache = None
        text = '\n'.join(n.get('text') or '' for n in nodes() or [])
        if '(register 0x' in text: break
        if find('Debugger tab: Internal Registers') is None and _inspector_opened:
            menu('Show debugger'); _time.sleep(1); cache = None
        if find('Hide raw register report') is None:
            tab = find('Debugger tab: Internal Registers')
            if tab is not None and find('Filter registers') is None:
                x, y, r, b = bounds(tab); tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
                # The first tap after a tab select can be swallowed on this
                # emulator under load; tap the tab again so the next tap lands.
                tap((x+r)/2, (y+b)/2); _time.sleep(.4); cache = None
            toggle = find('Show raw register report')
            if toggle is not None:
                x, y, r, b = bounds(toggle); tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
                if find('Hide raw register report') is None:   # the tap was swallowed; try once more
                    tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
    return text or ''

def leave_inspector():
    """Undo inspector_text(): back to the calculator if it opened the page,
    and collapse the raw report again (its huge text node makes FastDump
    truncate the hierarchy, hiding the register rows the checks read)."""
    global _inspector_opened, cache
    for _ in range(3):
        toggle = find('Hide raw register report')
        if toggle is None: break
        x, y, r, b = bounds(toggle); tap((x+r)/2, (y+b)/2); _time.sleep(.4); cache = None
    if _inspector_opened:
        try:
            menu('Show calculator')
        except AssertionError:
            # Already back on the calculator page (menu item 27 is hidden on page 0):
            # numeric()'s internal leave already navigated; nothing to undo.
            cache = None
            if find('Show calculator') is not None or find('Show debugger') is None:
                raise
    _inspector_opened = False


def calculator_shown():
    """(header, subtitle) of the menu drawer, opened with the hardware menu
    key and closed again: the app's own name for the calculator and skin it
    shows (MainActivity.menuTitle/menuSubtitle), where the window title was."""
    global cache
    _time.sleep(.3)
    shell('input', 'keyevent', 'KEYCODE_MENU')
    header = None
    for _ in range(12):
        _time.sleep(.4); cache = None
        texts = [n.get('text', '') for n in nodes() if n.get('package') == pkg]
        header = next((i for i, t in enumerate(texts) if t.startswith('Nonpareil+ - HP-')), None)
        if header is not None:
            break
    assert header is not None, 'Menu drawer header missing'
    result = (texts[header], texts[header+1] if header+1 < len(texts) else '')
    shell('input', 'keyevent', 'KEYCODE_MENU'); _time.sleep(.6); cache = None
    return result


def _png_size(data):
    assert data[:8] == b'\x89PNG\r\n\x1a\n', 'Not a PNG'
    return int.from_bytes(data[16:20], 'big'), int.from_bytes(data[20:24], 'big')


def _face_word(model, label):
    """MainActivity.orientationOf for a skin: Horizontal or Vertical by its face."""
    candidates = ([] if label == 'natural' else
                  ['files/skins/'+model+'-'+label, 'files/calculators/'+model+'-'+label])+['files/calculators/'+model]
    for base in candidates:
        try:
            kml = run('exec-out', 'run-as', pkg, 'cat', base+'/'+model+'.kml', binary=True).decode('utf-8', 'replace')
        except Exception:
            continue
        if _re.search(r'\bglobal\b', kml) and 'No such file' not in kml[:200]:
            image = _re.search(r'global\s+.*?\bimage\s+"([^"]+)"', _re.sub(r'#.*', '', kml), _re.S).group(1)
            w, h = _png_size(run('exec-out', 'run-as', pkg, 'head', '-c', '32', base+'/'+image, binary=True))
            return 'Horizontal' if w > h else 'Vertical'
    raise AssertionError('No KML for '+model+' '+label)


def expect_calculator(model, variant):
    """The app shows this model with this skin variant (natural, landscape,
    portrait or an installed label), by its drawer header and subtitle."""
    expected_title = 'Nonpareil+ - HP-'+model.upper()
    if variant == 'adaptive' or variant.endswith('-adaptive'):
        title, subtitle = calculator_shown()
        assert title == expected_title, (title, model)
        assert subtitle and not subtitle.startswith('Skin: '), subtitle
        return
    words = {'landscape': 'Horizontal', 'horizontal': 'Horizontal', 'portrait': 'Vertical', 'vertical': 'Vertical'}
    m = _re.fullmatch(r'(.*)-(horizontal|vertical|landscape|portrait)', variant)
    if variant in words or variant == 'natural':
        family, word = '', words.get(variant) or _face_word(model, 'natural')
    elif m:
        family, word = m.group(1), words[m.group(2)]
    else:
        family, word = variant, _face_word(model, variant)
    expected = 'Skin: '+(family+' — ' if family else '')+word
    # A skin or calculator change can turn the screen (in place) after
    # the menu closes; give it time to settle before judging what is shown.
    for attempt in range(8):
        shown = calculator_shown()
        if shown == (expected_title, expected):
            return
        _time.sleep(1)
    assert shown == (expected_title, expected), (shown, (expected_title, expected))


def face_geometry(ns, width, height, left, right, bottom, status, face_w, face_h, adaptive=False):
    """(scale, left, top) of a face on screen, as MainActivity.Calculator.onDraw
    places it: inside the system-bar insets (no action bar now),
    scaled uniformly, and, for a bitmap face with vertical room, moved below
    the overlaid menu button (46 dp)."""
    view = next(n for n in ns if n.get('class') == 'android.view.View' and n.get('focusable') == 'true')
    top = max(bounds(view)[1], status)
    scale = min((width-left-right)/face_w, (height-bottom-top)/face_h)
    density = int(_re.findall(r'(?:Physical|Override) density: (\d+)', shell('wm', 'density'))[-1])/160
    reserve = int(46*density+.5)  # MainActivity.dp: Math.round
    if not adaptive and height-bottom-top-face_h*scale >= reserve:
        top += reserve
    return scale, left+(width-left-right-face_w*scale)/2, top+(height-bottom-top-face_h*scale)/2


# ---- HP-41 Modules view (the old "Load HP-41 module" dialog
# and "Configure HP-41 modules" are gone). Four port boxes, each with its
# module (or "Empty"), a list of the bundled modules that port accepts, and
# Load/Replace, Remove and Move to… (HP41Modules.java).

def modules_view():
    """Open HP-41 > HP-41 modules and wait for its port boxes."""
    global cache
    menu('HP-41 modules')
    for _ in range(20):
        cache = None
        if find('Port 1') is not None:
            return
        _time.sleep(.3)
    shot('modules-view-failure')
    raise AssertionError('HP-41 modules view did not open')


def module_ports():
    """{port: label} as the view shows it ("Empty", or the module's name)."""
    global cache
    cache = None
    ns = nodes()
    texts = [n.get('text', '') for n in ns]
    out = {}
    for port in range(1, 5):
        if 'Port %d' % port in texts:
            i = texts.index('Port %d' % port)
            out[port] = next((t for t in texts[i+1:i+3] if t), '')
    return out


def _port_spinner(port):
    global cache
    for _ in range(4):
        cache = None
        n = find('Module for port %d' % port)
        if n is not None:
            return n
        _menu_scroll()
    raise AssertionError('No module list for port %d' % port)


def _port_button(port, labels):
    """The port's own Load/Replace, Remove or Move button: below its list, in its column."""
    x, y, r, b = bounds(_port_spinner(port))
    options = [n for n in nodes() if n.get('class') == 'android.widget.Button'
               and n.get('text', '').casefold() in [l.casefold() for l in labels]]
    options = [n for n in options if x <= (bounds(n)[0]+bounds(n)[2])/2 <= r and bounds(n)[1] >= y]
    assert options, 'No %s button for port %d' % ('/'.join(labels), port)
    return min(options, key=lambda n: bounds(n)[1])


def _answer(positive):
    """Answer a module-change confirmation, or raise with the app's refusal."""
    global cache
    _time.sleep(.8); cache = None
    texts = [n.get('text', '') for n in nodes()]
    if find('Cancel') is not None:
        for label in positive:
            if find(label) is not None:
                click(label); _time.sleep(1); cache = None
                return '\n'.join(t for t in texts if t)
    if find('OK') is not None and find('Port 1') is None:
        message = '\n'.join(t for t in texts if t)
        click('OK')
        raise AssertionError('Module change refused: '+message)
    return ''


def modules_load(port, match, picker=False):
    """Load the bundled module whose name contains match into port; returns any
    confirmation text. With picker (match "From file"), stop once Load has
    opened the system document picker."""
    global cache
    x, y, r, b = bounds(_port_spinner(port))
    tap((x+r)/2, (y+b)/2); _time.sleep(.6); cache = None
    for _ in range(6):
        item = next((n for n in nodes() if match.casefold() in n.get('text', '').casefold()
                     and n.get('class') in ('android.widget.CheckedTextView', 'android.widget.TextView')
                     and 'Port' not in n.get('text', '')), None)
        if item is not None:
            break
        if not _menu_scroll():
            break
        cache = None
    else:
        item = None
    if item is None:
        offered = [n.get('text') for n in nodes() if n.get('text')]
        shell('input', 'keyevent', 'KEYCODE_BACK'); _time.sleep(.5); cache = None  # close the list
        raise LookupError('No bundled module matching %r for port %d: %s' % (match, port, offered))
    x, y, r, b = bounds(item); tap((x+r)/2, (y+b)/2); _time.sleep(.5); cache = None
    btn = _port_button(port, ('Load', 'Replace'))
    x, y, r, b = bounds(btn); tap((x+r)/2, (y+b)/2)
    if picker:
        return ''
    asked = _answer(('Plug in', 'Replace'))
    ports = module_ports()
    assert ports.get(port) and ports[port] != 'Empty', 'Port %d still empty after loading %s: %s' % (port, match, ports)
    return asked


def modules_remove(port):
    """Remove the module in port; returns the confirmation text."""
    global cache
    btn = _port_button(port, ('Remove',))
    x, y, r, b = bounds(btn); tap((x+r)/2, (y+b)/2)
    asked = _answer(('Remove',))
    assert module_ports().get(port) == 'Empty', 'Port %d not empty after Remove' % port
    return asked


def modules_load_any(match):
    """Load the bundled module matching match into the first empty port that
    accepts it (the port rules of native/hp41_ports.c decide which do);
    returns that port."""
    refusals = []
    for port, label in sorted(module_ports().items()):
        if label != 'Empty':
            continue
        try:
            modules_load(port, match)
            return port
        except LookupError as why:
            refusals.append(str(why))
    raise AssertionError('No empty port accepts %r: %s' % (match, refusals))


def stock_pair():
    """Put the shown calculator on its stock bitmap pair. Since 0.16
    Auto (the default) opens the adaptive face; the bitmap harnesses measure
    stock faces, which Select skin offers as "Stock pair (...)" (the old Auto)
    or, for a model with one stock face, "Natural (...)"."""
    global cache
    menu('Select skin'); _time.sleep(.5); cache = None
    for prefix in ('Stock pair (', 'Natural ('):
        n = next((n for n in nodes() if n.get('text', '').startswith(prefix)), None)
        if n is not None:
            x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); _time.sleep(1); cache = None
            return prefix
    # The packages ship no stock skin: the harness measures the adaptive face, offered as
    # "<model> Adaptive" (or Auto, which opens it).
    for test in (lambda t: t.endswith(' Adaptive'), lambda t: t.startswith('Auto (adaptive')):
        n = next((n for n in nodes() if test(n.get('text', ''))), None)
        if n is not None:
            x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); _time.sleep(1); cache = None
            return 'adaptive'
    shot('stock-pair-failure')
    raise AssertionError('No stock or adaptive skin offered: '+str([n.get('text') for n in nodes() if n.get('text')]))
