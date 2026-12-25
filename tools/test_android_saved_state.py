#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Android app never loses a saved calculator: scenes on an installed debug APK.

    python3 tools/test_android_saved_state.py --serial emulator-5580 --apk app-debug.apk --output DIR [SCENE ...]

Uses the launcher, the keyboard and the screen as a person does, and `adb root` to look at
the app's files. It installs the APK and clears the app's data: use a disposable emulator.
Every scene leaves its screens in DIR. The update scene needs --old, an APK of an earlier
version signed with the same key.

Before a release (RELEASING.md), the finished packages, as they will be published:

    python3 tools/test_android_saved_state.py --serial emulator-5580 --release dist --output DIR first_start
"""
import argparse
import io
import re
import subprocess
import sys
import time
import traceback
import zipfile
from pathlib import Path
from struct import pack, unpack
from xml.etree import ElementTree

from PIL import Image, ImageChops

from check_result import finish

PKG = 'org.nonpareil.plus'
MODEL = PKG + '.MODEL'


def with_folders(apks):
    """The APKs with entries for folders: Android before 9 cannot list what is in them (release_zip.normalize_apk)."""
    found = []
    for apk in apks:
        with zipfile.ZipFile(apk) as archive:
            if any(n.endswith('/') for n in archive.namelist()):
                found.append(apk.name)
    return found


class Phone:
    def __init__(self, serial, output):
        self.adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', serial]
        self.output, self.shots, self.launcher = output, 0, True

    def run(self, *args, timeout=60, check=True):
        done = subprocess.run(self.adb + list(args), capture_output=True, timeout=timeout)
        if check and done.returncode:
            raise RuntimeError(f'{args}: {done.stdout[-300:]!r} {done.stderr[-300:]!r}')
        return done.stdout

    def shell(self, *args, **more):
        return self.run('shell', *args, **more).decode('utf-8', 'replace')

    def nodes(self):
        for _ in range(5):
            self.shell('uiautomator', 'dump', '/sdcard/np-ui.xml', check=False)
            text = self.shell('cat', '/sdcard/np-ui.xml', check=False)
            self.shell('rm', '-f', '/sdcard/np-ui.xml', check=False)
            if text.startswith('<?xml'):
                return list(ElementTree.fromstring(text).iter('node'))
            time.sleep(.5)
        raise RuntimeError('no window hierarchy')

    def find(self, label):
        for node in self.nodes():
            if label in (node.get('text'), node.get('content-desc')):
                x0, y0, x1, y1 = map(int, re.findall(r'\d+', node.get('bounds')))
                return (x0 + x1) // 2, (y0 + y1) // 2
        return None

    def wait(self, label, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            at = self.find(label)
            if at:
                return at
            time.sleep(.3)
        self.shot('missing')
        raise RuntimeError(f'{label!r} is not on the screen: ' +
                           ', '.join(filter(None, (n.get('text') or n.get('content-desc') for n in self.nodes())))[:600])

    def tap(self, label, hold=0):
        x, y = self.wait(label)
        if hold:
            self.shell('input', 'swipe', str(x), str(y), str(x), str(y), str(hold))
        else:
            self.shell('input', 'tap', str(x), str(y))
        time.sleep(.6)

    def key(self, *names):
        for name in names:
            self.shell('input', 'keyevent', name)
            time.sleep(.25)

    def type(self, digits):
        self.key(*('KEYCODE_' + d for d in digits))

    def shot(self, name):
        self.shots += 1
        image = Image.open(io.BytesIO(self.run('exec-out', 'screencap', '-p'))).convert('RGB')
        image.save(self.output / f'{self.shots:02}-{name}.png')
        return image

    def menu(self, label):
        """A command of the app's menu, scrolled to."""
        self.tap('Menu')
        for _ in range(8):
            at = self.find(label)
            if at and at[1] < 2200:
                break
            self.shell('input', 'swipe', '300', '1700', '300', '1000', '400')
            time.sleep(.6)
        self.tap(label)

    def keyboard(self):
        """Whether the on-screen keyboard is up."""
        return 'mInputShown=true' in self.shell('dumpsys', 'input_method')

    # The app
    def icon(self):
        """The app's icon in the launcher's list."""
        self.key('KEYCODE_HOME')
        time.sleep(1)
        for _ in range(4):                          # a hint of the launcher's can take the first swipe
            self.shell('input', 'swipe', '540', '1700', '540', '300', '200')
            time.sleep(1.5)
            if self.find('Calendar'):
                break
        return self.wait('Nonpareil+', 8)

    def launch(self):
        """A tap on the app's icon, without waiting for the calculator."""
        if self.launcher:
            self.icon()
            self.tap('Nonpareil+')
        else:                                       # what the launcher sends: NEW_TASK, RESET_TASK_IF_NEEDED
            self.key('KEYCODE_HOME')
            time.sleep(1)
            self.shell('am', 'start', '-a', 'android.intent.action.MAIN', '-c', 'android.intent.category.LAUNCHER',
                       '-n', PKG + '/.MainActivity', '-f', '0x10200000')

    def tap_icon(self):
        self.launch()
        self.ready()

    def shortcut(self, model, label):
        if not self.launcher:
            return self.view(model)
        self.icon()
        self.tap('Nonpareil+', hold=1200)
        self.shot('launcher')
        self.tap(label)
        self.ready()

    def settle_launcher(self):
        """The emulator's launcher can hang after a start: begin it anew, or do without it."""
        for _ in range(3):
            self.shell('am', 'force-stop', 'com.google.android.apps.nexuslauncher')
            self.key('KEYCODE_HOME')
            time.sleep(6)
            try:
                self.icon()
                self.key('KEYCODE_HOME')
                return
            except (RuntimeError, subprocess.TimeoutExpired):
                pass
        self.launcher = False
        print('  the launcher hangs: its intents are sent instead', flush=True)

    def view(self, model):
        """What a shortcut sends: NEW_TASK, and the CLEAR_TOP and SINGLE_TOP of calculatorIntent."""
        self.shell('am', 'start', '-W', '-a', 'android.intent.action.VIEW', '-n', PKG + '/.MainActivity',
                   '--es', MODEL, model, '-f', '0x34000000')
        self.ready()

    def ready(self, seconds=90):
        end = time.time() + seconds
        while time.time() < end:
            if 'mCurrentFocus' in (focus := self.shell('dumpsys', 'window')) and \
                    re.search(r'mCurrentFocus=.*' + re.escape(PKG), focus) and self.find('Menu'):
                time.sleep(.7)
                return
            time.sleep(.4)
        self.shot('not-ready')
        raise RuntimeError('the calculator did not open')

    def copies(self):
        text = self.shell('dumpsys', 'activity', 'activities')
        return len(set(re.findall(r'\* Hist +#\d+: ActivityRecord\{(\S+) \S+ ' + re.escape(PKG) + r'/\.MainActivity', text)))

    def kill(self):
        """As a crash or an empty battery: no onPause."""
        pid = self.shell('pidof', PKG, check=False).strip()
        if pid:
            self.shell('kill', '-9', pid)
        time.sleep(1)

    def files(self, folder=''):
        return self.shell('ls', f'/data/data/{PKG}/files/{folder}', check=False).split()

    def read(self, name):
        return self.run('exec-out', 'cat', f'/data/data/{PKG}/files/{name}')

    def write(self, name, data):
        """Into a file the app already has: owner and rights stay."""
        local = self.output / 'write.tmp'
        local.write_bytes(data)
        self.run('push', str(local), '/data/local/tmp/np-write')
        self.shell(f'cat /data/local/tmp/np-write > /data/data/{PKG}/files/{name}; rm /data/local/tmp/np-write')
        local.unlink()

    def task(self, package):
        return re.search(r'Task\{\S+ #(\d+)[^\n]*' + re.escape(package), self.shell('dumpsys', 'activity', 'activities'))[1]

    def visible(self, package):
        """One of its windows is on the screen."""
        windows = re.split(r'\n  Window #', self.shell('dumpsys', 'window', 'windows'))
        return any(package + '/' in w.split('\n')[0] and 'isOnScreen=true' in w and 'isVisible=true' in w for w in windows)

    def model(self):
        return re.search(r'name="model">([^<]*)', self.shell('cat', f'/data/data/{PKG}/shared_prefs/MainActivity.xml'))[1]

    def quiet_saves(self):
        """The saves of the calculator in front since clear_log(): (model, ms)."""
        return re.findall(r'quiet save (\S+) ([\d.]+) ms', self.shell('logcat', '-d', '-s', 'Nonpareil:I'))

    def clear_log(self):
        for _ in range(5):   # Android 8 cannot always
            if not subprocess.run(self.adb + ['logcat', '-c'], capture_output=True).returncode:
                return
            time.sleep(1)
        raise RuntimeError('the log cannot be cleared')

    def leave(self):
        self.key('KEYCODE_HOME')
        time.sleep(1.5)

    def backup_row(self):
        """The backup in the list of Open state, named by the file's time."""
        return next(n.get('text') for n in self.nodes() if (n.get('text') or '').startswith('Backup, '))

    def pick(self, name):
        """In the system's file picker: a file shown there, or one in Downloads."""
        time.sleep(1.5)
        if not self.find(name):
            self.tap('Show roots')
            self.tap('Downloads')
        self.shot('picker')
        self.tap(name)
        self.ready()


def same(one, other):
    """The same calculator with the same display. The clock and the menu button above are left
    out, and the part a soft keyboard can cover below. Drawing rounds a pixel by up to 3 of 255;
    another digit changes hundreds by 24 and more."""
    w, h = one.size
    part = (0, h * 11 // 100, w, h * 60 // 100)
    difference = ImageChops.difference(one.convert('RGB').crop(part), other.convert('RGB').crop(part))
    return one.size == other.size and max(high for _, high in difference.getextrema()) <= 16


class Scene:
    def __init__(self, phone, apk, old, pacs=(), earlier=()):
        self.phone, self.apk, self.old, self.pacs, self.failures = phone, apk, old, pacs, 0
        self.earlier = earlier
        self.missing = ''

    def check(self, name, good, detail=''):
        print(('  PASS ' if good else '  FAIL ') + name + ('' if good else f': {detail}'), flush=True)
        self.failures += not good

    def second_copy(self):
        """Shortcut, Home, app icon: one calculator, and what is keyed in there stays."""
        p = self.phone
        p.view('35')                               # known to the launcher from now on
        p.key('KEYCODE_HOME')
        p.shell('am', 'force-stop', PKG)
        p.shortcut('35', 'Open the HP-35')
        p.type('1')
        p.shot('from-shortcut')
        p.tap_icon()
        copies = p.copies()
        self.check('one-copy-after-the-icon', copies == 1, f'{copies} copies of the app')
        p.type('23')
        time.sleep(.5)
        newest = p.shot('newest-work')
        p.key('KEYCODE_BACK')
        time.sleep(1.5)
        p.shot('after-back')
        p.key('KEYCODE_HOME')
        time.sleep(1.5)
        p.shell('am', 'force-stop', PKG)
        p.tap_icon()
        kept = p.shot('opened-again')
        self.check('the-newest-work-is-kept', p.model() == '35' and same(kept, newest), 'see the screens')

    def second_window(self):
        """A second window of the app, asked for as a launcher can, leads to the one copy."""
        p = self.phone
        p.view('35')
        p.type('12')
        self.ask_for_another()
        p.shot('second-window')
        self.check('one-copy-when-another-is-asked-for', p.copies() == 1, f'{p.copies()} copies of the app')

    def ask_for_another(self):
        self.phone.shell('am', 'start', '-a', 'android.intent.action.MAIN', '-c', 'android.intent.category.LAUNCHER',
                         '-n', PKG + '/.MainActivity', '-f', '0x18001000')   # NEW_TASK, MULTIPLE_TASK, LAUNCH_ADJACENT
        time.sleep(4)

    def split_screen(self):
        """Beside another app: one calculator there too, and its work goes on in the full screen."""
        p = self.phone
        p.view('35')
        p.type('12')
        time.sleep(1)
        whole = p.shot('whole-screen')
        p.shell('am', 'start', '-a', 'android.settings.SETTINGS')
        time.sleep(3)
        p.shell('dumpsys activity service SystemUIService WMShell splitscreen moveToSideStage '
                + p.task('com.android.settings') + ' 1')
        time.sleep(2)
        p.view('35')
        p.shot('split')
        self.check('both-apps-are-on-the-screen', p.visible(PKG) and p.visible('com.android.settings'), 'see the screens')
        self.ask_for_another()
        p.shot('split-another')
        self.check('one-copy-in-split-screen', p.copies() == 1, f'{p.copies()} copies of the app')
        p.shell('am', 'force-stop', 'com.android.settings')
        time.sleep(3)
        p.view('35')
        self.check('the-same-calculator-after-it', same(p.shot('whole-screen-again'), whole), 'see the screens')

    def crash(self):
        """Killed in front, without onPause: what was keyed in is there again."""
        p = self.phone
        p.tap_icon()
        for model in ('35', '97', '75c'):
            p.view(model)
            time.sleep(2)
            p.clear_log()
            p.type('123')
            time.sleep(2.5)
            typed = p.shot(model + '-typed')
            print('  saves:', p.quiet_saves(), flush=True)
            p.kill()
            p.tap_icon()
            time.sleep(1)
            alike = False
            for _ in range(8):                      # the 75C's cursor blinks: some picture shows it as before
                alike = alike or same(typed, p.shot(model + '-after-the-crash'))
                if alike:
                    break
                time.sleep(.3)
            self.check(f'{model}-survives-a-crash', p.model() == model and alike, 'see the screens')

    def held_key(self):
        """Nothing is saved while a key is down: saving would let go of it. A long press latches it."""
        p = self.phone
        p.view('35')
        time.sleep(3)
        w, h = p.shot('before').size
        p.clear_log()
        at = [str(w // 2), str(h * 3 // 4)]
        p.shell('input', 'motionevent', 'DOWN', *at)
        time.sleep(3)
        during = p.quiet_saves()
        p.shot('held')
        p.shell('input', 'motionevent', 'UP', *at)
        time.sleep(3)
        latched = p.quiet_saves()
        p.shot('latched')
        p.shell('input', 'tap', *at)                # lets go of it
        time.sleep(3)
        after = p.quiet_saves()
        p.shot('let-go')
        self.check('not-saved-under-a-finger', not during, during)
        self.check('not-saved-while-latched', not latched, latched)
        self.check('saved-once-it-is-up', len(after) == 1, after)

    def held_paper_button(self):
        """The 97's paper button under a finger: the paper moves on, and is saved once it is up."""
        p = self.phone
        p.view('97')
        time.sleep(3)
        p.type('8')
        for _ in range(12):                         # lines to see moving
            p.shell('input', 'tap', '895', '1230')  # PRINT x
        time.sleep(4)
        p.shot('printed')
        p.clear_log()
        at = ['1037', '1057']
        p.shell('input', 'motionevent', 'DOWN', *at)
        time.sleep(2)
        one = p.shot('held-2-s')
        other = p.shot('held-on')
        during = p.quiet_saves()
        p.shell('input', 'motionevent', 'UP', *at)
        time.sleep(3)
        after = p.quiet_saves()
        p.shot('let-go')
        paper = (680, 760, 965, 990)
        self.check('the-paper-still-moves', self.differ(one, other, paper), 'see the screens')
        self.check('not-saved-with-the-paper-button-down', not during, during)
        self.check('saved-once-the-paper-button-is-up', len(after) == 1, after)

    def held_switch(self):
        """A finger rests on the 35's OFF/ON switch and then slides it: it still moves."""
        p = self.phone
        p.view('35')
        time.sleep(3)
        on = p.shot('on')
        p.clear_log()
        p.shell('input', 'motionevent', 'DOWN', '347', '657')
        time.sleep(2.5)
        during = p.quiet_saves()
        for x in ('320', '290', '262'):
            p.shell('input', 'motionevent', 'MOVE', x, '657')
        p.shell('input', 'motionevent', 'UP', '262', '657')
        time.sleep(3)
        after = p.quiet_saves()
        off = p.shot('slid-to-off')
        self.check('the-switch-still-moves', self.differ(on, off, (240, 620, 400, 690)), 'see the screens')
        self.check('not-saved-while-the-switch-is-held', not during, during)
        self.check('saved-once-the-switch-is-let-go', len(after) == 1, after)

    def damaged_cards(self):
        """A card collection, or its saved labels, that cannot be read: the calculator opens all the same."""
        p = self.phone
        p.view('67')
        p.leave()
        packaged = 'pacs/' + p.files('pacs')[0]
        path = f'/data/data/{PKG}/files'
        whole = p.read(packaged + '/manifest.xml')
        p.shell(f'cp -a {path}/{packaged} {path}/pacs/user-created; '
                f'mv {path}/pacs/user-created/manifest.xml {path}/pacs/user-created/labels.xml; '
                f'cp -a {path}/{packaged}/manifest.xml {path}/{packaged}/labels.xml')
        damaged = b'<library version="1"><pac'
        for what, name in (('packaged', packaged + '/manifest.xml'), ('labels', packaged + '/labels.xml'),
                           ('own', 'pacs/user-created/labels.xml')):
            p.shell('am', 'force-stop', PKG)
            p.write(name, damaged)
            p.launch()
            time.sleep(8)
            p.shot(what)
            self.check(f'{what}-damaged-and-it-starts', not p.find('CLOSE'), 'only Close is offered')
            if what == 'packaged':
                self.check('the-packaged-collection-is-whole-again', p.read(name) == whole, 'still damaged')
            else:
                self.check(f'{what}-damaged-is-said', p.find('OK'), 'no message')
                self.check(f'{what}-damaged-file-is-kept', p.read(name) == damaged, 'changed')
            p.write(name, whole)
            p.shell('am', 'force-stop', PKG)
        p.view('67')
        self.check('whole-again-and-nothing-is-said', not p.find('OK'), 'a message')

    def no_picker(self):
        """A device without a file picker: a message, and the app goes on."""
        p = self.phone
        p.view('67')
        pickers = re.findall(r'package:(\S+)', p.shell('pm', 'list', 'packages', 'documentsui'))
        for picker in pickers:
            p.shell('pm', 'disable-user', '--user', '0', picker)
        try:
            for command in 'Insert card', 'Open state…', 'Save state as…':
                name = re.sub('[^a-z]+', '-', command.lower()).strip('-')
                pid = p.shell('pidof', PKG, check=False).strip()
                p.menu(command)
                time.sleep(2)
                p.shot(name)
                now = p.shell('pidof', PKG, check=False).strip()
                self.check(f'{name}-does-not-stop-the-app', pid and now == pid and not p.find('Close app'),
                           f'{pid} is {now or "gone"}')
                self.check(f'{name}-says-why', p.find('OK'), 'no message')
                p.key('KEYCODE_HOME')
                p.shell('am', 'force-stop', PKG)
                p.view('67')
        finally:
            for picker in pickers:
                p.shell('pm', 'enable', picker)

    def _mount(self, name):
        p = self.phone
        p.menu('HP-75 HP-IL devices')
        p.tap(next(n.get('text') for n in p.nodes() if (n.get('text') or '').startswith('HDRIVE1')))
        p.tap('Mount image…')
        time.sleep(1.5)
        if not p.find(name):
            p.tap('Show roots')
            p.tap('Downloads')
        p.tap(name)
        time.sleep(2)

    def hp75_image(self):
        """Mount image with a copy of that name in the app: what the HP-75 wrote there is not lost without a question."""
        p = self.phone
        p.view('75c')
        # A LIF volume of 32 x 8 x 32 sectors; the same with a change; a blank medium.
        def volume(label):                          # its directory is empty
            return pack('>H6sIH2xIH2xIII', 0x8000, label, 2, 0x1000, 250, 1, 32, 8, 32).ljust(512, b'\0') + b'\xff' * 512
        fresh, written, blank = volume(b'SAMPLE'), volume(b'CHANGE'), bytes(1024)
        local = p.output / 'image.tmp'

        def chosen(data):
            local.write_bytes(data)
            p.run('push', str(local), '/sdcard/Download/disk.dat')
            local.unlink()
        chosen(fresh)
        self._mount('disk.dat')
        p.shot('first')
        p.tap('OK')
        copy = 'hp75/images/disk.dat'
        self.check('mounted', p.read(copy) == fresh, 'not copied')
        p.write(copy, written)                      # as the HP-75 does
        chosen(blank)
        for answer, left in ('KEEP IT', written), ('CANCEL', written), ('REPLACE', blank):
            self._mount('disk.dat')
            p.shot('again-' + answer.split()[0].lower())
            asked = p.find(answer)
            self.check(f'asks-before-{answer.split()[0].lower()}', asked, 'no question')
            if asked:
                p.tap(answer)
            self.check(f'after-{answer.split()[0].lower()}', p.read(copy) == left, 'the other image is there')
            if p.find('OK'):
                p.tap('OK')
        # ASSIGN IO asks for a name for each device; the drive's place among them does not matter.
        for line in 'ASSIGN%sIO', 'D1', 'D2', 'D3', "INITIALIZE%s':D1'", "INITIALIZE%s':D2'", "INITIALIZE%s':D3'":
            p.shell('input', 'text', f'"{line}"')
            p.key('KEYCODE_ENTER')
            time.sleep(3)
        for _ in range(20):
            time.sleep(1)
            head = p.read(copy)[:36]
            if head[:2] == b'\x80\x00':
                break
        p.shot('initialized')
        self.check('a-new-medium-in-the-drive', head[:2] == b'\x80\x00' and unpack('>III', head[24:36]) != (32, 8, 32), head.hex())
        p.shell('rm', '/sdcard/Download/disk.dat')

    def import_listing(self):
        """The system closes the app behind the picker of Program Memory, Import: it says so."""
        p = self.phone
        p.view('67')
        local = p.output / 'listing.tmp'
        local.write_text('LBL A\n1\n+\nRTN\n')
        p.run('push', str(local), '/sdcard/Download/listing.txt')
        local.unlink()
        p.menu('Program memory')
        p.shot('program-memory')
        p.tap('LISTING...')
        p.tap('Import...')
        for _ in range(20):                         # killed before it is stopped, the system would not open it again
            time.sleep(1)
            if p.find('listing.txt') or p.find('Show roots'):
                break
        time.sleep(4)
        p.kill()
        if not p.find('listing.txt'):
            p.tap('Show roots')
            p.tap('Downloads')
        p.tap('listing.txt')
        time.sleep(8)
        p.shot('after')
        texts = ' '.join(n.get('text') or '' for n in p.nodes())
        self.check('the-dropped-listing-is-said', 'mport' in texts and 'again' in texts, texts[:300])
        p.shell('rm', '/sdcard/Download/listing.txt')

    def recents(self):
        """Opened with a shortcut, changed with Choose calculator, closed with Back: Recents brings back the last one."""
        p = self.phone
        p.view('35')
        p.menu('Choose calculator…')
        p.shot('choose')
        p.tap('HP-21 Scientific Calculator (Woodstock)')
        p.ready()
        self.check('chosen', p.model() == '21', p.model())
        p.key('KEYCODE_BACK')
        time.sleep(2)
        p.key('KEYCODE_APP_SWITCH')
        time.sleep(2)
        p.shot('recents')
        p.shell('input', 'tap', '540', '1100')
        p.ready()
        p.shot('back')
        self.check('the-last-calculator-is-back', p.model() == '21', p.model())

    @staticmethod
    def differ(one, other, part):
        difference = ImageChops.difference(one.convert('RGB').crop(part), other.convert('RGB').crop(part))
        return max(high for _, high in difference.getextrema()) > 16

    def program(self):
        """An endless HP-41 program is not interrupted; the watch, which goes dark by itself, is saved after a key."""
        p = self.phone
        p.view('41cx')
        time.sleep(2)

        def shift(*more):
            p.key('KEYCODE_TAB', *('KEYCODE_' + k for k in more))
        p.key('KEYCODE_DEL', 'KEYCODE_F4')
        time.sleep(1)
        shift('L', '0', '0')                        # LBL 00, ISG 01, LBL 01, GTO 00
        shift('O', '0', '1')
        shift('L', '0', '1')
        shift('M', '0', '0')
        p.shot('41cx-program')
        p.key('KEYCODE_F4')
        shift('P')
        p.key('KEYCODE_0', 'KEYCODE_L', 'KEYCODE_0', 'KEYCODE_1')
        shift('P')
        p.key('KEYCODE_F7')
        time.sleep(2.5)                             # its R/S is saved
        p.shot('41cx-running')
        p.clear_log()
        time.sleep(10)
        running = p.quiet_saves()
        p.key('KEYCODE_F7')
        time.sleep(2.5)
        stopped = p.quiet_saves()
        result = p.shot('41cx-stopped')
        self.check('a-running-program-is-not-interrupted', not running, running)
        self.check('saved-when-it-has-stopped', len(stopped) > len(running), stopped)
        p.kill()
        p.tap_icon()
        time.sleep(1)
        self.check('its-result-survives-a-crash', same(p.shot('41cx-after-the-crash'), result), 'see the screens')
        p.view('01')
        time.sleep(2)
        p.clear_log()
        p.type('5')
        time.sleep(12)
        watch = p.quiet_saves()
        p.shot('01')
        self.check('the-watch-is-saved-after-a-key-and-when-dark', 1 <= len(watch) <= 2, watch)

    def save_state(self):
        """Save state, change something, leave, come back, Restore state: what was saved is back."""
        p = self.phone
        p.view('35')
        p.type('123')
        time.sleep(1)
        saved = p.shot('saved')
        p.menu('Save state')
        p.type('45')
        p.leave()
        p.tap_icon()
        p.shot('changed-and-back')
        p.menu('Restore state')
        time.sleep(1)
        self.check('restore-brings-back-what-was-saved', same(p.shot('restored'), saved), 'see the screens')
        p.view('97')                                # Save state was never used here
        p.type('67')
        p.leave()
        p.tap_icon()
        left = p.shot('97-left')
        p.menu('Restore state')
        time.sleep(1)
        self.check('without-a-saved-state-as-before', same(p.shot('97-restored'), left), 'see the screens')

    def files_and_backups(self):
        """Save state as and Open state through the file picker; the backup of Start fresh opens."""
        p = self.phone
        p.view('35')
        p.type('123')
        time.sleep(1)
        saved = p.shot('saved')
        p.menu('Save state as…')
        time.sleep(2)
        p.shot('save-as')
        p.tap('SAVE')
        p.ready()
        p.type('45')
        p.shot('changed')
        p.menu('Open state…')
        p.pick('35.nst')
        time.sleep(1)
        self.check('open-state-brings-the-file-back', same(p.shot('opened'), saved), 'see the screens')

        p.menu('Open state…')                       # a picker is open when a shortcut or the icon is tapped
        time.sleep(2)
        p.shot('picker-open')
        p.tap_icon()
        self.check('the-icon-leads-back-from-a-picker', p.copies() == 1 and p.model() == '35', (p.copies(), p.model()))
        self.check('nothing-lost-behind-the-picker', same(p.shot('back-from-picker'), saved), 'see the screens')
        p.menu('Open state…')
        time.sleep(2)
        p.view('97')
        self.check('a-shortcut-opens-its-calculator-over-a-picker', p.copies() == 1 and p.model() == '97', (p.copies(), p.model()))
        p.shot('97-over-picker')
        p.view('35')

        p.leave()
        whole = p.read('35.nst')
        p.kill()
        p.write('35.nst', b'damaged')
        p.launch()
        p.wait('START FRESH', 40)
        p.shot('damaged')
        p.tap('START FRESH')
        p.ready()
        p.shot('fresh')
        backup = [f for f in p.files() if f.startswith('35-saved-')]
        self.check('start-fresh-keeps-a-backup', len(backup) == 1 and p.read(backup[0]) == b'damaged', backup)
        p.menu('Open state…')
        p.shot('backups')
        p.tap(p.backup_row())
        time.sleep(1)
        p.shot('damaged-backup-refused')
        self.check('a-damaged-backup-is-refused', p.find('OK') or p.find('CLOSE'), 'no message')
        p.tap('SAVE IT AS A FILE…')
        time.sleep(2)
        p.shot('damaged-save-as')
        p.tap('SAVE')
        p.ready()
        copy = '/sdcard/Download/' + backup[0]
        self.check('it-can-be-saved-as-a-file', p.shell('cat', copy).strip() == 'damaged', p.shell('ls', '/sdcard/Download'))
        p.shell('rm', '-f', copy)
        p.write(backup[0], whole)                   # as when only a module was missing
        p.menu('Open state…')
        p.tap(p.backup_row())
        time.sleep(1)
        self.check('the-backup-opens', same(p.shot('backup-opened'), saved), 'see the screens')

    def replaced_states(self):
        """A state file of another calculator: what that one held is kept, five at most, and no other backup goes."""
        p = self.phone
        p.view('97')
        p.type('67')
        time.sleep(2)
        p.leave()
        held = p.read('97.nst')
        for i in range(5):
            p.write(f'97-replaced-{i}.nst', held)
            p.shell('touch', '-d', f'2026-01-0{i + 1}T00:00:00', f'/data/data/{PKG}/files/97-replaced-{i}.nst')
        for i in range(6):
            p.write(f'97-saved-{i}.nst', b'only copy')
        p.write('carried.nst', held)
        p.shell(f'cp /data/data/{PKG}/files/carried.nst /sdcard/Download/carried.nst')
        p.tap_icon()
        p.type('8')
        time.sleep(2)
        p.view('35')
        before = p.read('97.nst')
        p.menu('Open state…')
        p.pick('carried.nst')
        time.sleep(1)
        p.shot('opened')
        self.check('the-calculator-of-the-file-opens', p.model() == '97', p.model())
        kept = sorted(f for f in p.files() if f.startswith('97-replaced-'))
        new = [f for f in kept if f not in [f'97-replaced-{i}.nst' for i in range(5)]]
        self.check('five-stay-and-the-oldest-goes', len(kept) == 5 and len(new) == 1 and '97-replaced-0.nst' not in kept, kept)
        self.check('the-new-one-holds-what-was-replaced', len(new) == 1 and len(p.read(new[0])) > 1000 and p.read(new[0]) != held, len(before))
        saved = [f for f in p.files() if f.startswith('97-saved-')]
        self.check('no-other-backup-goes', len(saved) == 6 and all(p.read(f) == b'only copy' for f in saved), saved)
        p.shell('rm', '-f', '/sdcard/Download/carried.nst')

    def update(self):
        """From an earlier version: calculators, Save state and the backup of Start fresh are kept."""
        p = self.phone
        p.run('uninstall', PKG, check=False)
        p.run('install', '-t', str(self.old), timeout=180)
        p.tap_icon()
        for model, digits in (('35', '123'), ('97', '67'), ('41cx', '89'), ('75c', '456')):
            p.view(model)
            time.sleep(2)
            if model == '41cx':
                p.key('KEYCODE_DEL')
                time.sleep(1)
            p.type(digits)
            time.sleep(1)
            p.shot(f'{model}-in-the-old-version')
        p.view('35')
        p.menu('Save state')
        p.type('4')
        p.leave()
        before = {f: p.read(f) for f in p.files() if f.endswith('.nst')}
        print('  the old version left', sorted(before), flush=True)
        p.kill()
        # An old backup's name. Before Android 9 root's copy has no label of the app's: the app could not read it.
        there = f'cd /data/data/{PKG}/files; '
        label = re.search(r'u:object_r:\S+', p.shell(there + 'ls -lZ 97.nst'))[0]
        p.shell(there + f'cp -p 97.nst 97-saved-1234.nst; chcon {label} 97-saved-1234.nst')
        p.run('install', '-r', '-t', str(self.apk), timeout=180)
        self.check('the-update-keeps-every-file', all(p.read(f) == data for f, data in before.items()), p.files())
        p.tap_icon()
        for model in ('35', '97', '41cx', '75c'):
            p.view(model)
            time.sleep(2)
            p.shot(f'{model}-after-the-update')
            self.check(f'{model}-opens-after-the-update', p.model() == model and not p.find('OK') and not p.find('START FRESH'), 'a message')
        p.view('35')
        shown = p.shot('35-before-restore')
        p.menu('Restore state')
        time.sleep(1)
        if '35.nst' in p.files('saved-states'):     # since 0.107: what was saved, before the 4; until then the state as it was left
            p.shot('35-as-saved')
            p.type('4')
            time.sleep(1)
        self.check('restore-state-after-the-update', same(p.shot('35-restored'), shown), 'see the screens')
        p.view('97')
        shown = p.shot('97-as-updated')
        p.type('8')
        p.menu('Open state…')
        p.tap(p.backup_row())
        time.sleep(1)
        self.check('an-old-versions-backup-opens', same(p.shot('97-old-backup'), shown), 'see the screens')

    def first_start(self):
        """A new installation opens, and with --release the finished faceplate packages are offered;
        so are those of --earlier-pac, but for one with entries for folders before Android 9."""
        p = self.phone
        api = int(p.shell('getprop', 'ro.build.version.sdk'))
        print(f'  Android API {api}: {self.apk.name}', flush=True)
        for name in re.findall(r'package:(org\.nonpareil\.plus\S*)', p.shell('pm', 'list', 'packages', PKG)):
            p.run('uninstall', name)
        p.run('install', '-t', str(self.apk), timeout=180)
        p.shell('am', 'start', '-n', PKG + '/.MainActivity')
        try:
            p.ready()
            opened = True
        except RuntimeError:
            opened = False
        self.check('opens-after-a-new-installation', opened,
                   ', '.join(filter(None, (n.get('text') for n in p.nodes())))[:300])
        if not opened:
            return
        p.view('35')
        before = p.shot('35')
        p.type('77')
        time.sleep(1)
        self.check('a-calculator-works', not same(p.shot('35-77'), before), 'the keys change nothing')
        faces = {'classic': 'Classic Nonpareil (', 'photo': 'Photo ('}
        for pac in [*self.pacs, *self.earlier]:
            p.run('install', '-t', str(pac), timeout=180)
        if not self.pacs:
            self.missing = 'the faceplate packages: no --release'
        if not self.pacs and not self.earlier:
            return
        p.kill()
        p.view('15c')
        before = p.shot('default-face')
        p.menu('Select skin')
        time.sleep(1)
        p.shot('skins')
        offered = [n.get('text') or '' for n in p.nodes()]
        for pac in [*self.pacs, *self.earlier]:
            name = pac.name.split('-')[2]
            found = any(o.startswith(faces[name]) for o in offered)
            if api < 28 and with_folders([pac]):
                self.check(f'{name}-is-left-out', not found, offered)
                continue
            self.check(f'{name}-is-offered', found, offered)
        for pac in self.earlier if api >= 28 else ():
            name = pac.name.split('-')[2]
            p.tap(next(o for o in offered if o.startswith(faces[name])))
            p.ready()
            time.sleep(1)
            self.check(f'{name}-opens', not same(p.shot(name + '-face'), before), 'the same picture as before')

    def virtual_keyboard(self):
        """The HP-75C's on-screen keyboard closes when another calculator is chosen."""
        p = self.phone
        for way in 'shortcut', 'list':
            p.view('75c')
            time.sleep(1)
            p.menu('Virtual keyboard')
            time.sleep(2)
            p.shot(way + '-75c')
            self.check(way + '-opens', p.keyboard(), 'no on-screen keyboard')
            if way == 'shortcut':
                p.view('15c')
            else:
                p.menu('Choose calculator…')
                p.tap('HP-15C Programmable Scientific Calculator (Voyager)')
                p.ready()
            time.sleep(2)
            p.shot(way + '-15c')
            self.check(way + '-closes', p.model() == '15c' and not p.keyboard(), 'it is still up')


SCENES = [name for name in vars(Scene) if name not in ('check', 'ask_for_another', 'differ') and not name.startswith('_')]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--serial', required=True)
    package = parser.add_mutually_exclusive_group(required=True)
    package.add_argument('--apk', type=Path)
    package.add_argument('--release', type=Path, metavar='DIST', help='the folder of a finished release: its app and faceplate APKs')
    parser.add_argument('--earlier-pac', type=Path, action='append', default=[], metavar='APK',
                        help='a faceplate APK published before that is no longer released: first_start installs it too')
    parser.add_argument('--old', type=Path, help='an APK of an earlier version, for the update scene')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('scenes', nargs='*', metavar='SCENE', help=', '.join(SCENES))
    args = parser.parse_args()
    scenes = args.scenes or SCENES
    if 'update' in scenes and not args.old:
        parser.error('the update scene needs --old, an APK of an earlier version')
    pacs = []
    if args.release:
        apks = sorted(args.release.glob('nonpareil-plus-*.apk'))
        pacs = sorted(args.release.glob('nonpareil-faceplates-*.apk'))
        if len(apks) != 1 or not pacs:
            parser.error(f'{args.release}: {len(apks)} app APKs and {len(pacs)} faceplate APKs')
        args.apk = apks[0]
        wrong = with_folders(apks + pacs)
        for name in wrong:
            print(f'FAIL {name}: has entries for folders; Android before 9 cannot read it. Pack it with tools/release_zip.py.', flush=True)
        if wrong:
            return 1
    failed, missing = 0, []
    adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', args.serial]
    subprocess.run(adb + ['root'], check=True, capture_output=True)
    time.sleep(2)
    subprocess.run(adb + ['wait-for-device'], check=True)
    for name in scenes:
        started = time.time()
        output = args.output / name
        output.mkdir(parents=True, exist_ok=True)
        phone = Phone(args.serial, output)
        print(f'{name}:', flush=True)
        phone.run('uninstall', PKG, check=False)
        phone.run('install', '-r', '-t', str(args.apk), timeout=180)
        phone.settle_launcher()
        phone.shell('am', 'force-stop', PKG)
        scene = Scene(phone, args.apk, args.old, pacs, args.earlier_pac)
        try:
            getattr(scene, name)()
        except Exception:
            traceback.print_exc()
            scene.failures += 1
            try:
                phone.shot('stopped')
            except Exception:
                pass
        failed += bool(scene.failures)
        missing += [(name, scene.missing)] if scene.missing else []
        print(f'{name}: {"FAIL" if scene.failures else "SKIP in part" if scene.missing else "PASS"}, {time.time() - started:.0f} s', flush=True)
    status = finish(missing, what='the scenes')
    return 1 if failed else status


if __name__ == '__main__':
    sys.exit(main())
