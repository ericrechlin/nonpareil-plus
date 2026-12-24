# SPDX-License-Identifier: GPL-2.0-or-later
"""Shared distribution packaging for faceplate pacs."""
from pathlib import Path
import re
import subprocess

from release_notices import CLASSIC_UPSTREAM, pac_notices, stage, verify_archive
from release_zip import normalize_apk, write_zip

ROOT = Path(__file__).resolve().parents[1]
ACTION = 'org.nonpareil.plus.FACEPLATE_PAC'
VERSIONS = ROOT / 'tools/data/faceplate-pac-versions.txt'


def pac_version(pac):
    """The pac's version, from tools/data/faceplate-pac-versions.txt: its name (0.1) and the
    companion APK's versionCode."""
    for line in VERSIONS.read_text(encoding='utf-8').splitlines():
        found = re.fullmatch(r'([a-z0-9]+) name=(\d+(?:\.\d+)+) code=([1-9]\d*)', line.strip())
        if found and found[1] == pac:
            return found[2], int(found[3])
    raise ValueError(f'{VERSIONS.name}: no version for the {pac} pac')


def model_title(model):
    """The model's descriptive name: the title of its stock KML
    (nui/<family>/<folder>/<model>.kml). Every face of a model is titled with
    it, as tools/prepare_models.py stages the bundled Adaptive skins, so the
    window title names the calculator whichever skin is selected (144). A
    variant's KML label is the name View → Variant shows it by."""
    stock, = [*(ROOT / 'nui').glob(f'*/*/{model}.kml'), *(ROOT / 'nui').glob(f'*/{model}.kml')]
    return re.search(r'^\s*title\s+"([^"\n]*)"', stock.read_text(encoding='utf-8'), re.M)[1]


def build_apk(root, output, sdk, *, pac, title, version, code):
    sdk = sdk.resolve()
    tools = sdk / 'build-tools/35.0.0'
    manifest = root / 'AndroidManifest.xml'
    manifest.write_text(f'''<manifest xmlns:android="http://schemas.android.com/apk/res/android"
 package="org.nonpareil.plus.faceplates.{pac}" android:versionCode="{code}" android:versionName="{version}">
 <uses-sdk android:minSdkVersion="26" android:targetSdkVersion="35"/>
 <application android:label="{title}" android:hasCode="false" android:allowBackup="false">
  <activity android:name="android.app.Activity" android:exported="true">
   <intent-filter><action android:name="{ACTION}"/><category android:name="android.intent.category.DEFAULT"/></intent-filter>
  </activity>
 </application>
</manifest>''')
    unsigned = root / 'unsigned.apk'
    subprocess.run([tools/'aapt2', 'link', '-I', sdk/'platforms/android-35/android.jar',
                    '--manifest', manifest, '-A', root/'assets', '-o', unsigned], check=True)
    normalize_apk(unsigned, output, tools, kind=pac)


def package(root, output, *, pac, name, title, sdk=None, source=False, upstream=None):
    """Write NAME-VERSION.zip, which Windows and the web both extract, and with
    an SDK the unsigned companion NAME-VERSION.apk, labelled TITLE, VERSION being the
    pac's (pac_version). The file name doesn't affect the APK's application
    ID, org.nonpareil.plus.faceplates.PAC. Returns the files' base name."""
    version, code = pac_version(pac)
    name = f'{name}-{version}'
    assets = root / 'assets'
    folder = assets / 'faceplate-pacs' / pac
    notices = pac_notices(pac, ROOT, upstream)
    stage(folder, notices)
    if pac == 'classic' and upstream is None:
        # Classic conversion copies the verified upstream notice files into the runtime tree.
        notices.update({member: folder / member for member in CLASSIC_UPSTREAM})
    files = {p.relative_to(assets).as_posix(): p for p in folder.rglob('*') if p.is_file()}
    if source:
        from faceplate_sources import package_sources
        package_sources(output / f'{name}-source.zip', pac, files, upstream)
    write_zip(output / f'{name}.zip', files, kind=pac)
    prefix = f'faceplate-pacs/{pac}/'
    verify_archive(output / f'{name}.zip', notices, prefix)
    if sdk:
        build_apk(root, output / f'{name}.apk', sdk, pac=pac, title=title, version=version, code=code)
        verify_archive(output / f'{name}.apk', notices, 'assets/' + prefix)
    return name
