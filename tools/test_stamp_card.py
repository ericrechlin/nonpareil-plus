#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that authoring failures cannot publish a purported verified card."""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile


def publication_preload(binary, shim):
    """Keep the binary's dynamic ASan runtime first, without disabling checks.

    Inspect this locally built test executable rather than assuming the system
    C compiler uses the same sanitizer version as the target's compiler.
    Existing preload entries remain after the deterministic link interposer.
    Static/non-instrumented executables do not need a dynamic runtime prefix.
    """
    result = subprocess.run(["ldd", binary], capture_output=True, text=True)
    runtimes = []
    for line in result.stdout.splitlines():
        match = re.search(r"(?:libasan\.so[^\s]*|libclang_rt\.asan[^\s]*\.so)"
                          r"\s+=>\s+(/[^\s]+)", line)
        if match:
            runtime = str(Path(match.group(1)).resolve(strict=True))
            if runtime not in runtimes:
                runtimes.append(runtime)
    previous = os.environ.get("LD_PRELOAD", "")
    return ":".join(runtimes + [str(shim)] + ([previous] if previous else []))


def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: test_stamp_card.py <np-stamp-card> <97.kml> <67.kml>")
    binary, hp97, hp67 = map(lambda p: str(Path(p).resolve()), sys.argv[1:])
    source = Path(__file__).resolve().parents[1] / "pacs/cards-hp67-97-business"
    listing = source / "BD19A.listing"
    examples = source / "BD19A.examples"
    with tempfile.TemporaryDirectory(prefix="np-stamp-rejections-") as directory:
        root = Path(directory)
        output = root / "card.xml"
        result = subprocess.run([binary, hp97, str(listing), str(examples), str(output), hp67],
                                cwd=root, capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        assert output.read_bytes() == (source / "BD-19A.xml").read_bytes(), "non-reproducible card"
        output.unlink()


        def rejected(program, scenario, target67=hp67):
            result = subprocess.run([binary, hp97, str(program), str(scenario), str(output), target67],
                                    cwd=root, capture_output=True, text=True)
            assert result.returncode != 0, result.stderr
            assert not output.exists(), "failed validation published output"
            assert not list(root.glob("card.xml.*")), "candidate was not cleaned"

        wrong = root / "wrong.examples"
        wrong.write_text(examples.read_text().replace("1920.00", "1921.00"))
        rejected(listing, wrong)
        for decimals in ("10", "-1", "2x"):
            wrong.write_text("fix " + decimals + "\n" + examples.read_text())
            rejected(listing, wrong)
        for decimals in ("10", "-1", "2x"):
            wrong.write_text("eng " + decimals + "\n" + examples.read_text())
            rejected(listing, wrong)
        for flag in ("4", "-1", "0x", "00"):
            wrong.write_text("clearflag " + flag + "\n" + examples.read_text())
            rejected(listing, wrong)
        # Physical-key function edits must finish exactly the declared slots;
        # malformed commands must never produce a verified output card.
        bad_edits = [
            "patch 224:1", "patch 0:0", "patch 223:2", "patch -1:1",
            "patch 1:1x", "instruction 72/-52", "run 0",
            "patch 1:1\nrun 0", "patch 1:1\ninstruction 72/-52",
            "patch 1:1\ninstruction 72/-52\nrun 1",
            "patch 1:1\ninstruction 72/-52\ninstruction 72/-52",
            "patch 1:1\ninput 1", "patch 1:1\npatch 1:1",
        ]
        for sequence in ["/", "72/", "/-52", "72//-52", "72,/-52",
                         "72/-52,", "85/-52", "72/-64", "x/-52",
                         "72/-52x", "72/-52,-52,-52,-52,-52,-52,-52,-52,-52",
                         "72/0"]:  # 0 is in range but is not a physical HP-97 key.
            bad_edits.append("patch 1:1\ninstruction " + sequence + "\nrun 0")
        for edit in bad_edits:
            wrong.write_text(edit + "\n" + examples.read_text())
            rejected(listing, wrong)
        # Program swaps are direct-verification-only: a stamping scenario
        # must not replace the keyed program before its ROM write/reload check.
        wrong.write_text("card replacement.xml\n" + examples.read_text())
        rejected(listing, wrong)
        gap = root / "gap.listing"
        gap.write_text(listing.read_text().replace("001:", "002:"))
        rejected(gap, examples)
        # This reaches the final cross-model stage; a second HP-97 is not HP-67 validation.
        rejected(listing, examples, hp97)
        output.write_bytes(b"existing user data")
        result = subprocess.run([binary, hp97, str(listing), str(examples), str(output), hp67],
                                cwd=root, capture_output=True, text=True)
        assert result.returncode != 0 and output.read_bytes() == b"existing user data"
        output.unlink()
        second = root / "card.xml.side2.xml"
        second.write_bytes(b"existing second side")
        result = subprocess.run([binary, hp97, str(source / "BD01A.listing"),
                                 str(source / "BD01A.examples"), str(output), hp67],
                                cwd=root, capture_output=True, text=True)
        assert result.returncode != 0 and not output.exists()
        assert second.read_bytes() == b"existing second side"
        assert not list(root.glob("*.??????")), "two-side candidate was not cleaned"
        second.unlink()
        # The published BD01A sides were stamped with the manual SET STATUS
        # restored after the examples (pacs/card-status-audit).
        result = subprocess.run([binary, hp97, str(source / "BD01A.listing"),
                                 str(source / "BD01A.status.examples"), str(output), hp67],
                                cwd=root, capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        assert output.read_bytes() == (source / "BD-01A.xml").read_bytes()
        assert second.read_bytes() == (source / "BD-01A-2.xml").read_bytes()
        output.unlink()
        second.unlink()
        # Inject after the first successful link, not at the preflight check.
        # Replacing side 1 here models a writer interleaved before link 2.
        shim = root / "publication.c"
        shim.write_text(r'''#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char first[4096];
int link(const char *src, const char *dst) {
  static int (*real_link)(const char *, const char *);
  if (!real_link) real_link = dlsym(RTLD_NEXT, "link");
  if (!first[0]) {
    int rc = real_link(src, dst);
    if (!rc) snprintf(first, sizeof first, "%s", dst);
    return rc;
  }
  if (getenv("NP_TEST_REPLACE_FIRST")) {
    char moved[8192]; snprintf(moved, sizeof moved, "%s.moved", first);
    if (rename(first, moved)) _exit(90);
    FILE *f = fopen(first, "wx");
    if (!f) _exit(91);
    fputs("concurrent replacement", f); fclose(f);
  }
  FILE *f = fopen(dst, "wx");
  if (!f) _exit(92);
  fputs("concurrent second side", f); fclose(f);
  errno = EEXIST;
  return -1;
}
''')
        preload = root / "publication.so"
        subprocess.run(["cc", "-shared", "-fPIC", str(shim), "-o", str(preload), "-ldl"], check=True)
        preload_order = publication_preload(binary, preload)
        for replace in [False, True]:
            env = dict(os.environ, LD_PRELOAD=preload_order)
            env.pop("NP_TEST_REPLACE_FIRST", None)
            if replace:
                env["NP_TEST_REPLACE_FIRST"] = "1"
            result = subprocess.run([binary, hp97, str(source / "BD01A.listing"),
                                     str(source / "BD01A.status.examples"), str(output), hp67],
                                    cwd=root, capture_output=True, text=True, env=env)
            assert result.returncode == 1, result.stderr
            assert "partial publication (1/2 links)" in result.stderr, result.stderr
            assert "no card published" not in result.stderr
            assert second.read_bytes() == b"concurrent second side"
            moved = root / "card.xml.moved"
            if replace:
                assert output.read_bytes() == b"concurrent replacement"
                assert moved.read_bytes() == (source / "BD-01A.xml").read_bytes()
                moved.unlink()
            else:
                assert output.read_bytes() == (source / "BD-01A.xml").read_bytes()
            assert not list(root.glob("*.??????")), "private candidates were not cleaned"
            output.unlink()
            second.unlink()
        # Omitting side 2 must not count as successful execution on either model.
        for model in [hp67, hp97]:
            result = subprocess.run([binary, "--verify", model, str(source / "manifest.xml"),
                                     "BD01A", str(source / "BD01A.examples")],
                                    cwd=root, capture_output=True, text=True)
            assert result.returncode != 0, "incomplete two-side program falsely passed"
        for model in [hp67, hp97]:
            for ids in ["BD01A-2,BD01A", "BD01A,BD02A-2"]:
                result = subprocess.run([binary, "--verify", model, str(source / "manifest.xml"),
                                         ids, str(source / "BD01A.examples")],
                                        cwd=root, capture_output=True, text=True)
                # ROM side markers allow either insertion order; a mismatched
                # side must still fail the independent numerical scenario.
                expected = 0 if ids == "BD01A-2,BD01A" else 1
                assert (result.returncode == 0) == (expected == 0), result.stderr
    print("Single/two-side reproducibility, publication and function-edit rejections, reversed-side execution on both models passed")


if __name__ == "__main__":
    main()
