#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Inventory every editor creation site, including lazy, hidden and modal tools.

The UI tests exercise the question and the values. Here we independently walk
the production sources, so a new field in a tool the tests never show cannot
escape review. Consume each site once, even for repeated variable names.
"""
from collections import Counter
from html.parser import HTMLParser
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
errors = []


def verify(platform, found, groups, inventory):
    remaining = Counter(found)
    for owner, keys in groups.items():
        if not owner.startswith('#') and owner not in inventory:
            errors.append(f'{platform}: question missing {owner}')
        for key in keys.split():
            remaining[key] -= 1
    for key, n in remaining.items():
        if n:
            errors.append(f'{platform}: {key} ({"unclassified" if n > 0 else "missing"} x{abs(n)})')
    print(platform, len(found), 'editor sites')


def allocations(directory, pattern):
    found = []
    for file in directory.rglob('*'):
        if file.suffix not in ('.h', '.cpp', '.java', '.kt', '.xml'):
            continue
        source = file.read_text()
        expression = r'<(?:android\.widget\.)?EditText\b' if file.suffix == '.xml' else pattern
        for match in re.finditer(expression, source):
            name = re.search(r'([\w.]+(?:\[\w+\])?)\s*=\s*$', source[:match.start()])
            key = name[1] if name else 'line' + str(source.count('\n', 0, match.start()) + 1)
            found.append(file.stem + '.' + key)
    return found


android = root / 'android/app/src/main'
java = android / 'java/org/nonpareil/plus'
activity = (java / 'MainActivity.java').read_text()
question = activity.split('private Set<String> pendingToolEdits()')[-1].split('private AlertDialog toolQuestion')[0]
verify('Android', allocations(android, r'\bnew\s+(?:android\.widget\.)?EditText\s*\('), {
    '# Wand search and unscanned data retained in the activity': 'WandPanel.entry',
    'programMemory.hasEdits()': 'ProgramMemory.input ProgramMemory.field',
    'registerEditor.dirty()': 'RegisterEditor.input',
    'stackValues.hasEdits()': 'StackRegisters.value StackRegisters.registerEdit StackRegisters.elementEdit',
    'nutRam.hasEdits()': 'NutRamEditor.field',
    '# step count and trace range are command arguments': 'MainActivity.stepCount MainActivity.traceBank MainActivity.traceFirst MainActivity.traceLast',
    'dialogs.collectEdits(names)': (
        'DebuggerListing.field MainActivity.title MainActivity.input MainActivity.address '
        'MainActivity.peer MainActivity.out MainActivity.in MainActivity.host MainActivity.port '
        'MainActivity.address MainActivity.value ProgramMemory.name'),
    '# read-only draft copies': 'ProgramMemory.listing ProgramMemory.listing',
    '# module, register and mnemonic filters': 'HP41ModuleBrowser.search RegisterEditor.search ProgramMemory.filter'
}, question)
# A late setView bypasses the dialog builder's input snapshot.
for file in java.glob('*.java'):
    if re.search(r'\b(?:dialog|prompt|editor)\.setView\(', file.read_text()):
        errors.append(file.name + ': attach the complete view to the builder before create()')

native = root / 'native'
qt = native / 'qt'
desktop = (native / 'tool_edits.h').read_text()
qt_main = (qt / 'main_window.cpp').read_text()
qt_question = qt_main.split('bool MainWindow::toolsMayGo()')[-1].split('char message')[0]
fields = allocations(qt, r'\bnew\s+Q(?:LineEdit|(?:Plain)?TextEdit|(?:Double)?SpinBox)\b')
for file in qt.glob('*.cpp'):
    for edit in re.findall(r'(\w+)->setEditable\(true\)', file.read_text()):
        fields.append(file.stem + '.' + edit)
verify('Qt', fields, {
    '# Wand search and unscanned data retained on hide': 'modules_window.entry_',
    'NP_EDIT_PROGRAM': 'program_memory_window.text_ program_memory_window.picker_',
    'NP_EDIT_DEBUGGER': ('debugger_window.address_ debugger_window.editValue_ debugger_window.memoryAddress_ '
                         'debugger_window.ramAddress_ debugger_window.ramValue_'),
    '# trace range is a command argument': 'debugger_window.lo debugger_window.hi',
    '# number of instructions is a command argument': 'debugger_window.count',
    '# breakpoint address is a target': 'debugger_window.edit',
    'NP_EDIT_RAM': 'memory_windows.index_ memory_windows.value_',
    'NP_EDIT_FLAG': 'memory_windows.flag_',
    'NP_EDIT_ALPHA': 'memory_windows.alpha_',
    'NP_EDIT_HPIL': 'link_window.fields_[i]',
    'NP_EDIT_STACK': 'stack_window.row.edit stack_window.registerEdit_ stack_window.cellEdit_',
    '# read-only reports': ('modules_window.details_ memory_windows.view_ program_library_window.info_ '
                            'debugger_window.memory_ debugger_window.edit debugger_window.profileView_ main_window.view'),
    '# search filters': 'modules_window.search_ card_library_window.search_ program_memory_window.filter',
    '# application-modal card label and new program': 'main_window.title main_window.edits[i] program_memory_window.name'
}, qt_question)

win = (native / 'win32.c').read_text()
win_question = win.split('static bool tool_pending(')[-1].split('static bool tools_may_go(')[0]
found = []
for file in native.glob('win32*'):
    if file.suffix not in ('.h', '.c', '.rc'):
        continue
    source = file.read_text()
    for edit in re.finditer(r'(?i)"edit"|\b(?:WC_EDIT[AW]?|EDITTEXT|TVS_EDITLABELS|LVS_EDITLABELS|CBS_DROPDOWN)\b', source):
        line = source[source.rfind('\n', 0, edit.start()) + 1:edit.start()]
        if re.search(r'(?:strcmp|stricmp|strcmpiW)\([^)]*$', line):
            continue  # class name comparison, no control created
        code = source[edit.start():].split(';', 1)[0]
        if file.suffix == '.rc':
            code = code.split('\n', 1)[0]
        if 'ES_READONLY' in code and '?' not in code:
            continue
        key = file.stem
        if file.name == 'win32.c':
            proc = re.findall(r'LRESULT CALLBACK (\w+)\(', source[:edit.start()])
            number = re.search(r'\(HMENU\)\s*(\d+)', code)
            key = proc[-1] + '.' + (number[1] if number else 'i')
        found.append(key)
verify('Windows', found, {
    '# Wand search and unscanned data retained on close': 'win32_wand',
    'NP_EDIT_PROGRAM': 'win32_program_memory win32_program_memory win32_program_memory',
    'NP_EDIT_NUT': 'win32_nut_ram',
    'NP_EDIT_STACK': 'win32_user_registers win32_user_registers win32_matrices',
    'NP_EDIT_REGISTERS': 'win32_registers',
    'NP_EDIT_DEBUGGER': 'win32_debugger win32_debugger',
    '# trace range is a command argument': 'traceproc.20 traceproc.21',
    '# number of instructions is a command argument': 'stepnproc.1',
    '# breakpoint address is a target': 'breakpointproc.1',
    'NP_EDIT_RAM': 'memoryeditproc.1 memoryeditproc.2',
    '# set and clear act immediately': 'memoryeditproc.5',
    'NP_EDIT_ALPHA': 'memoryeditproc.7',
    '# repair acts on an address immediately': 'memoryeditproc.10',
    'NP_EDIT_HPIL': 'hpilproc.i',
    'NP_EDIT_INFRARED': 'infraredproc.i',
    'NP_EDIT_PILBOX': 'serialproc.1 serialproc.2',
    '# search filters': 'win32_cards win32_module_browser',
    '# modal card label and program name': 'win32 win32 win32 win32 win32 win32 win32_program_memory'
}, win_question)
for name in set(re.findall('NP_EDIT_[A-Z]+', desktop)) - {'NP_EDIT_COUNT'}:
    if name not in win_question or (name not in qt_question and name not in {'NP_EDIT_NUT', 'NP_EDIT_REGISTERS'}):
        errors.append('missing desktop handler for ' + name)


class Forms(HTMLParser):
    def __init__(self):
        super().__init__()
        self.fields = []
        self.dialog = ''

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'dialog':
            self.dialog = attrs.get('id', '')
        if tag in ('input', 'textarea') or 'contenteditable' in attrs:
            # The settings take effect on change. File controls open native pickers.
            if attrs.get('type') not in ('checkbox', 'range', 'radio', 'file', 'button', 'hidden'):
                self.fields.append(attrs.get('id') or self.dialog or repr(attrs))

    def handle_endtag(self, tag):
        if tag == 'dialog':
            self.dialog = ''


def browser_fields(folder):
    form = Forms()
    for file in (root / folder).glob('*.html'):
        form.feed(file.read_text())
    for file in (root / folder).glob('*.js'):
        source = file.read_text()
        for match in re.finditer(r"""createElement\(['"](input|textarea)['"]\)|\.contentEditable\s*=""", source):
            # Count creation sites even if a ROM with this tool is not loaded.
            if re.search(r"""\.type\s*=\s*['"](file|checkbox|radio|range)['"]""", source[match.end():match.end()+100]):
                continue
            names = re.findall(r'^function (\w+)\(', source[:match.start()], re.M)
            form.fields.append(file.stem + '.' + (names[-1] if names else '?'))
    return form.fields


js = (root / 'web/app.js').read_text()
inventory = js.split('const toolFields = [')[-1].split('];')[0]
ids = re.findall(r"'([a-z][a-z0-9-]+)'", inventory)
verify('Web', browser_fields('web'), {
    '# Wand search and unscanned data retained on hide': 'app.wandPanel',
    'of toolFields': ' '.join(ids),
    'programHasEdits()': 'pm-text progmem-new-name',
    'stackHasEdits()': 'storage-edit matrix-edit app.refreshStack',
    'registerDirtyFields()': 'app.rebuildRegisterEditor',
    'nutRamEditing': 'app.nutRamEdit',
    '# page navigation takes effect on change': 'inspect-page',
    '# search filters': 'register-filter library-search module-browser-search app.progmemRender',
    '# modal card label': 'card-lettering ' * 6
}, js.split('async function allowToolSwitch(')[-1].split('function stackHasEdits(')[0])
verify('Lite', browser_fields('lite'), {
    'programHasDraft()': 'program-name program-text',
    '# modal card label': 'card-label-title cards.decodeCardArt'
}, (root / 'lite/programs.js').read_text())
if errors:
    sys.exit('\n'.join(errors))
print('PASS editor inventory')
