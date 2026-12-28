#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the notices in finished release ZIPs and APKs with the original inputs."""
import argparse
import os
from pathlib import Path
import tempfile
from zipfile import ZipFile

from native_version import asset_names
from release_notices import (CLASSIC_UPSTREAM, ROOT, app_notices, check_libxml, file_bytes,
                             pac_notices, pac_sources, source_notices, verify_archive)
from check_apk_signer import new_pacs
from faceplate_pac import pac_version
from source_policy import libxml_source


def check(dist, web_build, xml):
    names = asset_names(ROOT)
    check_libxml(ROOT, xml)
    windows = app_notices("windows")
    web = app_notices("web", web_build=web_build)
    packages = [
        (names["win64"], windows, ""),
        (names["win64"].replace("-win64.zip", "-win32.zip"), windows, ""),
        (names["web"], web, ""),
        (names["apk"], app_notices("android"), "assets/"),
        (names["source"], source_notices(ROOT, xml), "nonpareil-plus/"),
    ]
    for pac in new_pacs():
        version, _ = pac_version(pac)
        name = f"nonpareil-faceplates-{pac}-{version}"
        source_prefix = name + "-source/"
        source_archive = name + "-source.zip"
        sources = {path: ROOT / path for path in pac_sources(pac).values()}
        notices = pac_notices(pac)
        if pac == "classic":
            with ZipFile(dist / source_archive) as archive:
                for target, original in CLASSIC_UPSTREAM.items():
                    member = "upstream/" + original
                    notices[target] = archive.read(source_prefix + member)
                    sources[member] = notices[target]
        prefix = f"faceplate-pacs/{pac}/"
        packages.extend([
            (name + ".zip", notices, prefix),
            (name + ".apk", notices, "assets/" + prefix),
            (source_archive, sources, source_prefix),
        ])
    for name, expected, prefix in packages:
        verify_archive(dist / name, expected, prefix)
        print(f"{name}: {len(expected)} notices and indexes match their sources")


def self_test():
    """Exercise the same finished-archive check when a host build has no release packages."""
    expected = app_notices("android")
    with tempfile.TemporaryDirectory() as folder:
        apk = Path(folder) / "test.apk"
        for defect in ("", "missing", "changed"):
            with ZipFile(apk, "w") as archive:
                for name, source in expected.items():
                    if name == "COPYING" and defect == "missing":
                        continue
                    data = file_bytes(source)
                    if name == "COPYING" and defect == "changed":
                        data += b"\n"
                    archive.writestr("assets/" + name, data)
            try:
                verify_archive(apk, expected, "assets/")
            except ValueError as failure:
                if not defect or "assets/COPYING" not in str(failure):
                    raise
            else:
                if defect:
                    raise AssertionError(f"The checker accepted a {defect} license")
    # A notice is read by users: it may not send them to a scratch folder of a build machine.
    for name, source in sorted(expected.items()):
        if b"/tmp/np-" in file_bytes(source) or b"/home/" in file_bytes(source):
            raise AssertionError(f"{name} names a folder of the machine it was written on")
    print("Exact notices passed. Missing and modified notices failed.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dist", nargs="?", type=Path, default=os.environ.get("NP_NOTICE_ARTIFACTS"))
    parser.add_argument("--web-build", type=Path, default=ROOT / "build/wasm")
    parser.add_argument("--xml", type=Path, default=libxml_source(ROOT / "build/win64", ROOT))
    args = parser.parse_args()
    if args.dist is None:
        self_test()
    else:
        check(args.dist, args.web_build, args.xml)


if __name__ == "__main__":
    main()
