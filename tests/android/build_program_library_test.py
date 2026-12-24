#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the isolated instrumentation APK for the Program Library (ProgramLibraryTest).

It needs the debug APK's compiled classes (android/: `./gradlew --offline -q assembleDebug`) and runs
against that APK on a device or emulator:

    adb -s SERIAL install -r android/app/build/outputs/apk/debug/app-debug.apk
    adb -s SERIAL install -r <output>
    adb -s SERIAL shell am instrument -w org.nonpareil.programlibrarytests/org.nonpareil.plus.ProgramLibraryTest

--test DuplicateNamesTest builds the 637 test (a program whose name is already in memory) the same way.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile
import zipfile
p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('--sdk', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--test', default='ProgramLibraryTest', help='the instrumentation class (ProgramLibraryTest or DuplicateNamesTest)')
a = p.parse_args()
root = Path(__file__).resolve().parents[2]
jar = a.sdk / 'platforms/android-35/android.jar'
build_tools = a.sdk / 'build-tools/35.0.0'
classes = root / 'android/app/build/intermediates/javac/debug/compileDebugJavaWithJavac/classes'
a.output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='np-android-program-library-') as tmp:
    work = Path(tmp)
    (work/'classes').mkdir(); (work/'dex').mkdir()
    manifest = work/'AndroidManifest.xml'
    manifest.write_text(f'''<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.nonpareil.programlibrarytests">
<uses-sdk android:minSdkVersion="26" android:targetSdkVersion="35"/>
<application android:debuggable="true"/>
<instrumentation android:name="org.nonpareil.plus.{a.test}" android:targetPackage="org.nonpareil.plus"/>
</manifest>''')
    sources = ['FinalArtifactTest.java', 'RegisterEditorTest.java', 'ProgramLibraryTest.java', a.test + '.java']   # the base class names RegisterEditorTest
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:-options', '-cp', str(jar)+':'+str(classes), '-d', str(work/'classes'),
                    *[str(root/'tests/android'/s) for s in sources]], check=True)
    subprocess.run([str(build_tools/'d8'), '--lib', str(jar), '--output', str(work/'dex'), *map(str, (work/'classes').rglob('*.class'))], check=True)
    unsigned = work/'unsigned.apk'
    subprocess.run([str(build_tools/'aapt2'), 'link', '-I', str(jar), '--manifest', str(manifest), '-o', str(unsigned)], check=True)
    with zipfile.ZipFile(unsigned, 'a') as z:
        z.write(work/'dex/classes.dex', 'classes.dex')
    aligned = work/'aligned.apk'
    subprocess.run([str(build_tools/'zipalign'), '-f', '4', str(unsigned), str(aligned)], check=True)
    subprocess.run([str(build_tools/'apksigner'), 'sign', '--ks', str(Path.home()/'.android/debug.keystore'), '--ks-pass', 'pass:android',
                    '--out', str(a.output), str(aligned)], check=True)
print(a.output)
