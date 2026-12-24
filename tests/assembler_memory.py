#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise lexer-string ownership on reductions, discards and repeated passes.

Run with an ASan/LSan-instrumented uasm and detect_leaks=1. uasm historically
returns zero for source diagnostics; this test does not change that contract.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

uasm = str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory(prefix="np-assembler-memory-") as directory:
    root = Path(directory)
    for arch in ("classic", "woodstock", "nut"):
        instruction = "go to start" if arch == "classic" else "nop"
        source = root / (arch + ".asm")
        include = root / "body.asm"
        include.write_text(instruction + "\n")
        source.write_text(f''' .arch {arch}
.copyright "replaced notice"
.copyright "final notice"
.license "replaced license"
.license "GPL-3.0-only"
start:
.ifdef start
.if start == start
.include "body.asm"
.endif
.endif
.ifndef missing
.include "body.asm"
.endif
.if 0
.include "not-opened.asm"
skipped_identifier tokens
.endif
''')
        obj = root / (arch + ".obj")
        listing = root / (arch + ".lst")
        result = subprocess.run([uasm, "-o", str(obj), "-l", str(listing), str(source)],
                                capture_output=True, text=True, check=True)
        assert "0 errors detected, 0 warnings" in result.stderr, result.stderr
        width = 3 if arch == "nut" else 4
        word = 3 if arch == "classic" else 0
        expected = ("# COPYRIGHT: final notice\n# SPDX-License-Identifier: GPL-3.0-only\n"
                    + f"0000:{word:0{width}o}\n0001:{word:0{width}o}\n")
        assert obj.read_text() == expected, obj.read_text()
        # Discard identifiers/strings through each parser's error recovery,
        # then confirm the following valid instruction still assembles.
        with source.open("a") as stream:
            stream.write('nonsense identifiers "discarded"\n.arch "bad-token"\n')
            stream.write(instruction + "\n")
        result = subprocess.run([uasm, "-o", str(obj), str(source)],
                                capture_output=True, text=True, check=True)
        assert obj.read_text() == expected + f"0002:{word:0{width}o}\n", obj.read_text()
        assert "Sanitizer" not in result.stderr and "runtime error:" not in result.stderr
print("PASS assembler metadata, include/conditional, and discarded-token ownership (3 architectures)")
