# SPDX-License-Identifier: GPL-2.0-or-later
"""Common base of the HP-41 installed-APK harnesses (test_android_features,
printer, rambox and ui).

A harness defines a (with serial, output, hierarchy_jar), root, pkg and adb,
then exec()s this file into its globals:

    exec(compile((root/'tools/android_harness.py').read_text(),'android_harness','exec'),globals())

It brings in the shared UI helpers of tools/test_android_layouts.py (FastDump
hierarchy, taps, menus, face geometry from the KML, rotation, readiness), the
0.14 chrome (tools/android_chrome.py: the "Menu" button, the debugger page,
the HP-41 Modules view) and the byte-restore envelope
(tools/android_envelope.py). Keys are pressed through the face's KML, so no
screen size or coordinate is assumed.
"""
import ast as _ast
import uuid as _uuid

cache = None
hierarchy_remote = None
hierarchy_file = '/sdcard/np-hp41-ui.xml'
asset_cache = set()
app_started = False
asset_baseline = None
rotation_times = []

_HELPERS = {'run', 'shell', 'nodes', 'bounds', 'tap', 'find', 'click', 'scroll', 'choose', 'shot', 'Skin',
            'read_file', 'exists', 'write_file', 'pref', 'pref_value', 'pull_skin', 'skin', 'wait_ready',
            'rotate', 'message_text', 'numeric', 'power_on', 'CURRENT_SKIN_LABELS'}
_source = _ast.parse((root/'tools/test_android_layouts.py').read_text())
_selected = [n for n in _source.body
             if (isinstance(n, (_ast.FunctionDef, _ast.ClassDef)) and n.name in _HELPERS)
             or (isinstance(n, _ast.Assign) and any(getattr(t, 'id', None) in _HELPERS for t in n.targets))]
assert {getattr(n, 'name', None) or n.targets[0].id for n in _selected} == _HELPERS, 'Shared UI helpers changed'
exec(compile(_ast.Module(body=_selected, type_ignores=[]), 'layout-helpers', 'exec'), globals())
_layout_nodes = nodes


def nodes():
    """layouts' dump, retried: a FastDump taken while a dialog or the skin
    is changing can fail twice in a row on a loaded emulator."""
    for attempt in range(4):
        try:
            return _layout_nodes()
        except (subprocess.SubprocessError, ET.ParseError):
            if attempt == 3:
                raise
            time.sleep(1)


exec(compile((root/'tools/android_chrome.py').read_text(), 'android_chrome', 'exec'), globals())
exec(compile((root/'tools/android_envelope.py').read_text(), 'android_envelope', 'exec'), globals())


def asset_metadata():
    return None  # rotate() compares it only when a harness sets asset_baseline


token = _uuid.uuid4().hex[:10]


def harness_open():
    """Envelope first, then the FastDump helper (it never idles on a live debugger)."""
    global hierarchy_remote, hierarchy_file
    envelope_open(a.output)
    hierarchy_remote = '/data/local/tmp/np-hp41-'+token+'.jar'
    hierarchy_file = '/data/local/tmp/local/tmp/np-hp41-'+token+'.xml'
    shell('mkdir', '-p', '/data/local/tmp/local/tmp')
    run('push', a.hierarchy_jar, hierarchy_remote)


def harness_close():
    try:
        envelope_close()
    finally:
        shell('rm', '-f', hierarchy_remote, hierarchy_file, '/data/local/tmp/'+Path(hierarchy_file).name)


def capture(name):
    """A screenshot and the visible text, saved as evidence; returns the text."""
    global cache
    time.sleep(.7)  # let menu and page animations finish
    cache = None
    shot(name)
    text = '\n'.join(n.get('text', '') for n in nodes())
    (a.output/(name+'.txt')).write_text(text)
    return text


# HP-41 keys by what the old fixed-coordinate taps pressed: ON is button 1 of
# the HP-41 KMLs (tools/test_android_layouts.py power_on); the rest are host
# keys of the KML's scancode map.
def hp41_on(s):
    s.press(1); time.sleep(.6)


def hp41_keys(s, keys):
    for key in keys:
        s.host(key)
    time.sleep(.6)


def display_box(s):
    """The face's display rectangle on screen (x, y, w, h), from the KML."""
    body = re.search(r'\ndisplay\s+(.*?\nend)', s.text, re.S).group(1)
    x, y = map(int, re.search(r'offset\s+(\d+)\s+(\d+)', body).groups())
    w, h = map(int, re.search(r'size\s+(\d+)\s+(\d+)', body).groups())
    return s.left+x*s.scale, s.top+y*s.scale, w*s.scale, h*s.scale


def swipe_display(s, left=True):
    """A horizontal swipe across the calculator's display (no key starts there)."""
    global cache
    x, y, w, h = display_box(s)
    cy = int(y+h/2)
    a0, a1 = (int(x+w*.85), int(x+w*.15)) if left else (int(x+w*.15), int(x+w*.85))
    shell('input', 'swipe', a0, cy, a1, cy, 300); time.sleep(.8); cache = None


def swipe_page(left=True):
    """A horizontal swipe across the middle of the back or debugger page."""
    global cache
    ns = nodes()
    r, b = max(bounds(n)[2] for n in ns), max(bounds(n)[3] for n in ns)
    y = b//2
    a0, a1 = (int(r*.8), int(r*.2)) if left else (int(r*.2), int(r*.8))
    shell('input', 'swipe', a0, y, a1, y, 300); time.sleep(.8); cache = None


def saf_open(name):
    """Pick a file from Downloads in the system document picker."""
    global cache
    time.sleep(1.5); cache = None
    if find(name) is None:
        for label in ('Show roots', 'Open navigation drawer'):
            if find(label) is not None:
                click(label); time.sleep(.8); break
        click('Downloads'); time.sleep(1)
    for _ in range(10):
        cache = None
        if find(name) is not None:
            click(name); time.sleep(1.5); cache = None; return
        scroll()
    raise AssertionError('Document picker does not show '+name)


def modules_load_file(local, name):
    """Load a module file through a port's "From file…" and the system document
    picker, into the first empty port that takes it; returns that port. The
    file is pushed to Downloads (removed again by the envelope)."""
    global cache
    envelope_push(local, '/sdcard/Download/'+name)
    refusals = []
    for port, label in sorted(module_ports().items()):
        if label != 'Empty':
            continue
        modules_load(port, 'From file', picker=True)
        saf_open(name); time.sleep(1); cache = None
        if find('Cancel') is not None:
            for label2 in ('Plug in', 'Replace'):
                if find(label2) is not None:
                    click(label2); time.sleep(1); cache = None; break
        if find('OK') is not None and find('Port 1') is None:
            refusals.append('port %d: %s' % (port, [n.get('text') for n in nodes() if n.get('text')]))
            click('OK'); time.sleep(.5); cache = None
            continue
        if module_ports().get(port, 'Empty') != 'Empty':
            return port
        refusals.append('port %d: still empty' % port)
    raise AssertionError('No empty port took %s: %s' % (name, refusals))
