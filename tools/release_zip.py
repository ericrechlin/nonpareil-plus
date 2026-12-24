# SPDX-License-Identifier: GPL-2.0-or-later
"""Unix archive metadata shared by the application and Classic faceplate packages."""
from pathlib import Path, PurePosixPath
import json
import stat
import struct
import subprocess
import tempfile
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def file_times(names, kind, root):
    snapshot = root / 'pac-timestamps.json'
    if kind in ('classic', 'photo') and snapshot.is_file():
        saved = json.loads(snapshot.read_text(encoding='utf-8'))
        if saved['pac'] != kind:
            raise ValueError(f'Timestamp snapshot belongs to {saved["pac"]}, not {kind}')
        stamps = saved['files']
        return {name: stamps[name.removeprefix('assets/')] for name in names}
    from package_times import PackageTimes
    return PackageTimes(root).files(names, kind)


class ReleaseZip:
    def __init__(self, archive, stamps, *, folders=True):
        self.archive = archive
        self.stamps = stamps
        if not folders:
            return
        directories = {}
        for name, epoch in stamps.items():
            for parent in PurePosixPath(name).parents:
                if parent != PurePosixPath('.'):
                    directories[parent] = max(directories.get(parent, epoch), epoch)
        for parent, epoch in sorted(directories.items()):
            directory = self.entry(str(parent) + '/', stat.S_IFDIR | 0o755, epoch)
            directory.external_attr |= 0x10
            self.archive.writestr(directory, b'')

    @staticmethod
    def entry(name, mode, epoch):
        info = zipfile.ZipInfo(name, time.gmtime(epoch)[:6])
        info.create_system = 3
        info.external_attr = mode << 16
        # DOS time has two-second resolution. Also store the exact UTC mtime.
        info.extra = struct.pack('<HHBI', 0x5455, 5, 1, epoch)
        return info

    def add(self, name, data, *, executable=False, compression=zipfile.ZIP_DEFLATED, level=None):
        info = self.entry(name, stat.S_IFREG | (0o755 if executable else 0o644), self.stamps[name])
        self.archive.writestr(info, data, compression, compresslevel=level)


def write_zip(output, files, *, kind, root=ROOT, executables=(), level=None, stamps=None):
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        path = Path(tmp) / output.name
        with zipfile.ZipFile(path, 'w') as archive:
            writer = ReleaseZip(archive, stamps if stamps is not None else file_times(files, kind, root))
            for name, source in sorted(files.items()):
                data = source if isinstance(source, bytes) else source.read_bytes()
                writer.add(name, data, executable=name in executables, level=level)
        path.replace(output)


def normalize_apk(source, output, tools, *, kind='android'):
    """The APK as it is published but for its signature, which tools/sign_release.py adds: the entries sorted and
    dated, without a signature of the build's, aligned. Both applications require Android 8+."""
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        unaligned, aligned = (Path(tmp) / n for n in ('unaligned.apk', 'aligned.apk'))
        # aapt sometimes leaves the UTF-8 bit clear on UTF-8 names.
        with zipfile.ZipFile(source, metadata_encoding='utf-8') as original, zipfile.ZipFile(unaligned, 'w') as archive:
            files = [entry.filename for entry in original.infolist() if not entry.is_dir()]
            # No entries for folders: with them the app does not start on Android 8.0 and 8.1 (it cannot
            # copy its calculators out of the package), and no faceplate package is offered there.
            writer = ReleaseZip(archive, file_times(files, kind, ROOT), folders=False)
            for entry in sorted(original.infolist(), key=lambda item: item.filename):
                if not entry.is_dir():
                    writer.add(entry.filename, original.read(entry), compression=entry.compress_type)
        subprocess.run([tools/'zipalign', '-P', '16', '4', unaligned, aligned], check=True)
        aligned.replace(output)
