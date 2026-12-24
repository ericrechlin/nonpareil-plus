#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the isolated instrumentation APK for printer paper as plain text (tests/android/PaperTextTest.java),
with the known printouts of tests/fixtures/paper-text as its assets."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import shutil
import zipfile
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--sdk', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[2]
jar = a.sdk / 'platforms/android-35/android.jar'
build_tools = a.sdk / 'build-tools/35.0.0'
classes = root / 'android/app/build/intermediates/javac/debug/compileDebugJavaWithJavac/classes'
a.output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='np-paper-text-') as tmp:
    work = Path(tmp)
    (work/'classes').mkdir(); (work/'dex').mkdir()
    manifest = work/'AndroidManifest.xml'
    manifest.write_text('''<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.nonpareil.papertexttests">
<uses-sdk android:minSdkVersion="26" android:targetSdkVersion="35"/>
<application android:debuggable="true"/>
<instrumentation android:name="org.nonpareil.plus.PaperTextTest" android:targetPackage="org.nonpareil.plus"/>
</manifest>''')
    subprocess.run(['javac','-source','8','-target','8','-cp',str(jar)+':'+str(classes),'-d',str(work/'classes'),str(root/'tests/android/FinalArtifactTest.java'),str(root/'tests/android/RegisterEditorTest.java'),str(root/'tests/android/PaperTextTest.java')],check=True)
    subprocess.run([str(build_tools/'d8'),'--lib',str(jar),'--output',str(work/'dex'),*map(str,(work/'classes').rglob('*.class'))],check=True)
    shutil.copytree(root/'tests/fixtures/paper-text', work/'assets/paper-text')
    unsigned=work/'unsigned.apk'
    subprocess.run([str(build_tools/'aapt2'),'link','-I',str(jar),'--manifest',str(manifest),'-A',str(work/'assets'),'-o',str(unsigned)],check=True)
    with zipfile.ZipFile(unsigned,'a') as z:z.write(work/'dex/classes.dex','classes.dex')
    aligned=work/'aligned.apk'
    subprocess.run([str(build_tools/'zipalign'),'-f','4',str(unsigned),str(aligned)],check=True)
    subprocess.run([str(build_tools/'apksigner'),'sign','--ks',str(Path.home()/'.android/debug.keystore'),'--ks-pass','pass:android','--out',str(a.output),str(aligned)],check=True)
print(a.output)
