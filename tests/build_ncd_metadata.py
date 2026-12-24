#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check ROM attribution survives NCD generation, including numbered notices."""
import gzip
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

with tempfile.TemporaryDirectory(prefix="np-ncd-metadata-") as directory:
    root = Path(directory)
    notices = ["Copyright 2026 Example One", "Copyright 2026 Example Two"]
    (root / "fixture.obj").write_text(
        "".join("# COPYRIGHT: " + notice + "\n" for notice in notices)
        + "# SPDX-License-Identifier: GPL-2.0-or-later\n0000:000\n"
    )
    template = root / "fixture.xml"
    for expected_hash in (None, hashlib.sha256(bytes(4)).hexdigest()):
        hash_attr = '' if expected_hash is None else f' hash="{expected_hash}"'
        template.write_text(
            f'<calcdef arch="nut"><obj_file addr_space="inst"{hash_attr}>fixture.obj</obj_file>'
            '<chip><memory addr_space="inst" banks="0" base_addr="0" size="1"/>'
            '<memory addr_space="data" banks="0" base_addr="0" size="1"/>'
            '</chip></calcdef>'
        )
        output = root / "fixture.ncd"
        subprocess.run([sys.argv[1], str(template), "--obj-path", str(root),
                        "-o", str(output)], check=True)
        data = output.read_bytes()
        if data.startswith(b"\x1f\x8b"):
            data = gzip.decompress(data)
        document = ET.fromstring(data)
        assert document.find("obj_file") is None
        memory = document.find("chip/memory")
        assert memory is not None
        assert set(memory.attrib) == {
            "addr_space", "banks", "base_addr", "size", "copyright", "copyright2", "license"
        }, memory.attrib
        assert {memory.get("copyright"), memory.get("copyright2")} == set(notices)
        assert memory.get("license") == "GPL-2.0-or-later"
        assert memory.find("loc").get("data") == "0x000"
        assert document.find("chip/memory[@addr_space='data']/loc") is None
print("NCD metadata: both copyright notices and license preserved")
