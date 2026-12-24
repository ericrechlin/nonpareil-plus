#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit release archives and standalone pages, including their embedded data."""
import argparse
import base64
import getpass
import gzip
import hashlib
import html
import io
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tarfile
import tempfile
from zipfile import ZipFile


# The private terms are not in this file. They are read from a file outside the repository (see
# terms_file below), so the checker can ship in the public source.
GENERAL = {
    "home folder": rb"/home/(?!(?:user|username|you|name|example|runner|build|builder|dev|nobody|ubuntu)/)"
                   rb"[A-Za-z_][A-Za-z0-9._-]*/",
    # the same folder seen from Windows: \\wsl.localhost\SYSTEM\home\NAME\, also as written inside JSON
    "home folder (WSL)": rb"\\home(?:\\|\\\\)(?!(?:user|username|you|name|example|runner|build|builder|dev|nobody|ubuntu)\\)"
                         rb"[A-Za-z_][A-Za-z0-9._-]*\\",
    # C:\Users\NAME\ as written in text, and C:\\Users\\NAME\\ as written inside JSON, C or Python strings, or with /
    "Windows user folder": rb"[a-z]:(?:\\|\\\\|/)Users(?:\\|\\\\|/)(?!(?:Public|Default|All Users|user|username|you|name|example)[\\/])"
                           rb"[^\\\s\"'<>|/]+[\\/]",
    # the same folder seen from WSL: /mnt/c/Users/NAME/
    "Windows user folder (WSL)": rb"/mnt/[a-z]/Users/(?!(?:Public|Default|All Users|user|username|you|name|example)/)[^/\s\"'<>|\\]+/",
    # the scratch and work folders of the tools that did the work, and the folder name it derives from a home folder
    "scratch folder": rb"/tmp/" rb"(?:claude-|hp-work)|/-home-[A-Za-z]",
    "access token": rb"(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}|AKIA[0-9A-Z]{16}"
                    rb"|xox[baprs]-[A-Za-z0-9-]{10,}|-----BEGIN [A-Z ]*PRIVATE KEY-----)",
}
TERMS_VARIABLE = "NP_PRIVACY_TERMS"
# What Ubuntu's own libraries, bundled in the AppImage, hold that looks like an access token: {file in the AppImage: SHA-256
# of each such text}. Only that text in that file is passed over (known_text): a key pasted behind one of the headers, the
# same text in another file, and every other kind of hit are still reported. After an Ubuntu update a changed text is
# reported again: look at it, then change its line here.
KNOWN = {
    "usr/lib/libQt6Network.so.6": {   # the four PEM headers its TLS code compares with
        "3021d90eb9437b2d8f30e8363695c4418b5e5f1870801b5c317e9398ee0f572d",
        "8bcac7908eb950419537b91e19adc83ce2c9cbfdacf4f81157fdadfec11f7017",
        "07b213c05939fb7f3f763f3ff68e73ba65d602ab7c027b9a535cb60e845ffcbb",
        "33ea101ddbe7c33be8f143a2779736d0264a4f4c8f323331a4aa9a1f72d8ab2a",
    },
    "usr/lib/libgio-2.0.so.0": {   # one PEM header
        "dec643eed02d96980d7003df682d77b28a23f90a6d2a0961886c8953c2e8cb4e",
    },
    "usr/lib/libgnutls.so.30": {   # the published keys of its own self-tests, each whole
        "c72070fc1ffb2df729650b949157c85ec03d8ec9743ba7956c03e21d385bce4e",
        "3de5d1d9ca9af8e24d29bab925c3d500c2cdd11a06c4a2c6a6b336e73bb3ad56",
        "b8369cc647a1e1e8f8e420b6b8580c36223f89b0f8e70281732d028aebf15fac",
        "f8766749b0c6f9b5661364568226af0ba7ae8d87c0073df24e440de4417521cd",
        "293216817f0d585f0b54f225582f59e7b2e2a795b5f8002e2d71c5e3d49ce9b0",
        "d653005e4d23cf91e3572fe8148ab6db2e474924d9711838521d3ba352b193f5",
        "a0b9679665e29ac220dfb0b366317e1b9dd5fe31e9def8b2e511669a041389ae",
        "934b3e9bfd9936c5e30c7f0ed7d36a05e2044f755c0aa433e1d6bef6a68d1391",
        "80ec06e06b06635bcad5c71b0e9e7a3516c02133c682a2369b09599addb8d7f3",
        "f4b1de2f94f1df2d588ff6c18290e0f7f5091267b9ef0da8433c622bad3d127a",
    },
    "usr/lib/libssh.so.4": {   # one PEM header
        "03d104c669e3c7b6be7f989db8b12c8b910d3be8c1e2a73c9369d3cc0ba803b5",
    },
    "usr/lib/libunistring.so.5": {   # part of a run of letters in its Unicode names
        "9103350cce17b3e46c97994f20396b630eb81b4359990e7c184f2d79253a55d4",
    },
}


def terms_file(environ=os.environ):
    """The file named by NP_PRIVACY_TERMS, or None. One term per line; `re:` starts a regular expression;
    blank lines and lines starting with # are ignored."""
    return environ.get(TERMS_VARIABLE) or None


def read_terms(path):
    terms = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            terms.append(line)
    if not terms:
        raise SystemExit(f"{path}: no private terms in the file")
    return terms


def term_pattern(terms):
    parts = [t[3:].encode() if t.startswith("re:") else re.escape(t.encode()) for t in terms]
    return re.compile(b"|".join(parts), re.I)


GENERIC_NAMES = {"root", "user", "username", "you", "name", "example", "runner", "build", "builder", "dev",
                 "nobody", "ubuntu", "admin", "docker", "work", "job", "home", "guest"}


def machine_user_names(environ=os.environ, home=None):
    """The names of the account that runs the scan: a release must not carry them anywhere, not only in a path.
    The home folder counts only when it is a person's (/home/NAME, /Users/NAME), not a job's (/work/home)."""
    names = {environ.get("USER"), environ.get("LOGNAME")}
    home = Path.home() if home is None else Path(home)
    if home.parent.name in {"home", "Users"}:
        names.add(home.name)
    if environ is os.environ:
        try:
            names.add(getpass.getuser())
        except (KeyError, OSError):
            pass
    return sorted(name for name in names if name and len(name) >= 4 and name.lower() not in GENERIC_NAMES)


def build_patterns(terms=(), user_names=None):
    patterns = {label: re.compile(pattern, re.I) for label, pattern in GENERAL.items()}
    if terms:
        patterns["private term"] = term_pattern(terms)
    names = machine_user_names() if user_names is None else user_names
    if names:
        # The name as a word of text: its neighbours are spaces or punctuation (or the file's ends), not letters,
        # digits or the unprintable bytes of compressed data, where four letters turn up by chance.
        edge = rb"[\t\r\n !-/:-@\[-`{-~]"
        patterns["user name of this machine"] = re.compile(
            rb"(?:(?<=" + edge + rb")|\A)(?:" + b"|".join(re.escape(name.encode()) for name in names)
            + rb")(?:(?=" + edge + rb")|\Z)", re.I)
    return patterns


def load_patterns():
    path = terms_file()
    return build_patterns(read_terms(path) if path else ())


PATTERNS = load_patterns()


def say_terms():
    """Say which kind of check this run is. True when private terms were given."""
    if terms_file():
        print(f"Private terms read from the file named by {TERMS_VARIABLE}.")
        return True
    print(f"No private terms were given ({TERMS_VARIABLE} is not set): general checks only "
          "(home and user folders, access tokens, private keys).")
    return False
PAYLOAD = re.compile(rb'<script id="payload" type="application/json">(.*?)</script>', re.S)
BASE85_FIELDS = ("wasm", "library", "cards", "rear", "hp75Library")


def variants(data, suffix):
    yield data
    if suffix in {".exe", ".dll", ".dex", ".arsc", ".xml"} and b"\0" in data:
        yield data.replace(b"\0", b"")
    if b"&" in data and suffix in {".html", ".xml", ".kml", ".svg", ".md"}:
        yield html.unescape(data.decode(errors="replace")).encode()


def known_text(data, match):
    """The SHA-256 of all that a hit is about: a key with everything behind its header up to the string's end (the next
    zero byte), or else the hit itself."""
    end = data.find(b"\0", match.end()) if match[0].startswith(b"-----") else match.end()
    return hashlib.sha256(data[match.start():end if end >= 0 else len(data)]).hexdigest()


def scan_words(label, words, patterns):
    """Names that belong to an entry (what a link points to, an owner), never read as a file of the label's kind."""
    for reason, pattern in (patterns or PATTERNS).items():
        if any(pattern.search(word.encode(errors="replace")) for word in (label, *words)):
            yield label, reason


def scan_deb(label, data, patterns):
    """A .deb: an ar archive with two tar files, the control data and the installed files."""
    if not data.startswith(b"!<arch>\n"):
        raise ValueError(f"{label} is not a .deb")
    position, tars = 8, 0
    while position < len(data):
        name = data[position:position + 16].decode().strip().rstrip("/")
        size = int(data[position + 48:position + 58])
        body = data[position + 60:position + 60 + size]
        position += 60 + size + size % 2
        if not name.startswith(("control.tar", "data.tar")):
            yield from scan(f"{label}/{name}", body, patterns)
            continue
        tars += 1
        with tarfile.open(fileobj=io.BytesIO(body)) as archive:
            for member in archive:
                path = f"{label}/{member.name.removeprefix('./')}"
                yield from scan_words(path, (member.linkname, member.uname, member.gname), patterns)
                if member.isfile():
                    yield from scan(path, archive.extractfile(member).read(), patterns)
    if tars != 2:
        raise ValueError(f"{label}: expected the control and the data archive, found {tars}")


def scan_appimage(label, data, patterns):
    """An AppImage: the runtime, an ELF program, and behind it a squashfs image (read with unsquashfs)."""
    if data[:4] != b"\x7fELF" or len(data) < 64:
        raise ValueError(f"{label} is not an AppImage")
    start = struct.unpack_from("<Q", data, 40)[0] + struct.unpack_from("<H", data, 58)[0] * struct.unpack_from("<H", data, 60)[0]
    if data[start:start + 4] != b"hsqs":
        raise ValueError(f"{label}: no squashfs image behind the runtime")
    yield from scan(f"{label}/runtime", data[:start], patterns)
    with tempfile.TemporaryDirectory(prefix="np-privacy-") as folder:
        image, tree = Path(folder, "image"), Path(folder, "tree")
        image.write_bytes(data[start:])
        try:
            subprocess.run(["unsquashfs", "-quiet", "-no-progress", "-no-xattrs", "-dest", str(tree), str(image)],
                           check=True, stdout=subprocess.DEVNULL)
        except FileNotFoundError:
            raise SystemExit(f"{label}: unsquashfs is needed to read it (package squashfs-tools)") from None
        for path in sorted(tree.rglob("*")):
            name = path.relative_to(tree).as_posix()
            if path.is_symlink():
                yield from scan_words(f"{label}/{name}", (os.readlink(path),), patterns)
            elif path.is_file():
                yield from scan(f"{label}/{name}", path.read_bytes(), patterns, KNOWN.get(name, ()))


def scan(label, data, patterns=None, known=()):
    """(label, reason) for every hit in the file and in what it holds. KNOWN: digests of texts that are no access token."""
    suffix = Path(label).suffix.lower()
    payload = PAYLOAD.search(data) if suffix == ".html" else None
    if payload and payload[1].strip() == b"@PAYLOAD@":
        payload = None
    visible = data[:payload.start()] + data[payload.end():] if payload else data
    is_archive = suffix in {".apk", ".zip", ".jar", ".deb", ".appimage"}
    visible_variants = [label.encode()]
    if not is_archive:
        visible_variants.extend(variants(visible, suffix))
    for reason, pattern in (patterns or PATTERNS).items():
        if known and reason == "access token":
            found = any(known_text(part, match) not in known for part in visible_variants for match in pattern.finditer(part))
        else:
            found = any(pattern.search(part) for part in visible_variants)
        if found:
            yield label, reason
    if suffix == ".deb":
        yield from scan_deb(label, data, patterns)
    elif suffix == ".appimage":
        yield from scan_appimage(label, data, patterns)
    elif is_archive:
        with ZipFile(io.BytesIO(data)) as archive:
            for member in archive.infolist():
                if not member.is_dir():
                    yield from scan(f"{label}/{member.filename}", archive.read(member), patterns)
    elif suffix == ".gz" and data.startswith(b"\x1f\x8b"):
        yield from scan(label[:-3], gzip.decompress(data), patterns)
    if payload:
        parts = json.loads(payload[1])
        for name, encoded in parts.get("files", {}).items():
            yield from scan(f"{label}/{name.lstrip('/')}", gzip.decompress(base64.b64decode(encoded)), patterns)
        for field in BASE85_FIELDS:
            if isinstance(parts.get(field), str):
                decoded = gzip.decompress(base64.b85decode(parts[field].replace(":", "<")))
                yield from scan(f"{label}/{field}", decoded, patterns)
                if field == "hp75Library":
                    for _, _, _, entries in json.loads(decoded):
                        for _, filename, ext, contents in entries:
                            yield from scan(f"{label}/{filename}{ext}", base64.b64decode(contents), patterns)
        for field in ("notices", "moduleBytes"):
            if field in parts:
                # Older Lite pages and emu-web's hold these as base64 ("H4sI" is gzip's start).
                packed = parts[field]
                packed = base64.b64decode(packed) if packed.startswith("H4sI") else \
                    base64.b85decode(packed.replace(":", "<"))
                yield from scan(f"{label}/{field}", gzip.decompress(packed), patterns)


def artifacts(paths):
    for path in paths:
        if path.is_dir():
            yield from sorted(file for file in path.rglob("*")
                              if file.is_file() and file.suffix.lower() in {".zip", ".apk", ".html", ".deb", ".appimage"})
        else:
            yield path


def self_test():
    # Invented names: the real terms are never in this file.
    patterns = build_patterns(["zorbleby", "re:fnord[ ._-]+quux"], user_names=["snorkelwick"])
    # a job's account (USER=job, HOME=/work/home) has no name worth looking for; a person's home folder has
    assert not build_patterns(user_names=["snorkelwick"])["user name of this machine"].search(b"\x03\x9dSnorkelWICK\x01\xc1")
    assert build_patterns(user_names=["snorkelwick"])["user name of this machine"].search(b"\x03 'snorkelwick' \x01")
    assert machine_user_names({"USER": "job"}, "/work/home") == []
    assert machine_user_names({"USER": "root"}, "/home/snorkelwick") == ["snorkelwick"]
    probe = b"contact@" + b"zorbleby.example"
    encoded = base64.b64encode(gzip.compress(probe)).decode()
    page = (b'<script id="payload" type="application/json">'
            + json.dumps({"files": {"face.kml": encoded}}).encode() + b"</script>"
            + b"")
    packaged = io.BytesIO()
    with ZipFile(packaged, "w") as archive:
        archive.writestr("model.html", page)
        archive.writestr("readme.txt", b"see github.com/Fnord_Quux/example")
        archive.writestr("notes.txt", b"built in /ho" + b"me/somebody/work/tree/")
        archive.writestr("win.txt", b"C:\\Us" + b"ers\\somebody\\Desktop\\x")
        archive.writestr("json.txt", b'{"root": "C:\\\\Us' + b'ers\\\\somebody\\\\AppData\\\\Temp"}')
        archive.writestr("wsl.txt", b"/mnt/c/Us" + b"ers/somebody/Downloads/x.zip")
        archive.writestr("scratch.txt", b"in /tm" + b"p/claude-1000/-ho" + b"me-somebody/abc/scratchpad")
        archive.writestr("work.txt", b"in /tm" + b"p/hp-" + b"work/somebody")
        archive.writestr("wslhome.txt", b"\\\\wsl.localhost\\Linux\\ho" + b"me\\somebody\\work")
        archive.writestr("slash.txt", b"C:/Us" + b"ers/somebody/Desktop")
        archive.writestr("key.txt", b"-----BEGIN RSA PRIV" + b"ATE KEY-----")
        archive.writestr("check.py", b"assert 'snorkel" + b"wick' not in listing")
        archive.writestr("fine.txt", b"/ho" + b"me/user/example and C:\\Us" + b"ers\\Public\\x and "
                         + b'"C:\\\\Us' + b'ers\\\\Public\\\\x", /mnt/c/Us' + b"ers/Public/x, my-home-screen, combo-home-owner.mod")
    assert set(scan("test.zip", packaged.getvalue(), patterns)) == {
        ("test.zip/model.html/face.kml", "private term"),
        ("test.zip/readme.txt", "private term"),
        ("test.zip/notes.txt", "home folder"),
        ("test.zip/win.txt", "Windows user folder"),
        ("test.zip/json.txt", "Windows user folder"),
        ("test.zip/wsl.txt", "Windows user folder (WSL)"),
        ("test.zip/scratch.txt", "scratch folder"),
        ("test.zip/work.txt", "scratch folder"),
        ("test.zip/wslhome.txt", "home folder (WSL)"),
        ("test.zip/slash.txt", "Windows user folder"),
        ("test.zip/key.txt", "access token"),
        ("test.zip/check.py", "user name of this machine"),
    }
    assert not list(scan("clean.txt", b"Public license: GPL-3.0-only.", patterns))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", nargs="*", type=Path)
    parser.add_argument("--require-terms", action="store_true",
                        help=f"fail unless {TERMS_VARIABLE} names a file of private terms (release scripts)")
    args = parser.parse_args()
    self_test()
    have_terms = say_terms()
    if args.require_terms and not have_terms:
        print(f"{TERMS_VARIABLE} is required here and is not set.")
        return 2
    paths = args.paths or [Path(path) for path in os.getenv("NP_PRIVACY_ARTIFACTS", "").split(os.pathsep) if path]
    if not paths:
        print("Package privacy scanner self-test passed.")
        return 0
    files = list(dict.fromkeys(artifacts(paths)))
    if not files:
        parser.error("no release ZIPs, APKs, Linux packages or HTML pages found")
    findings = set()
    for path in files:
        findings.update(scan(path.name, path.read_bytes()))
    for label, reason in sorted(findings):
        print(f"{label}: {reason}")
    print(f"Scanned {len(files)} release files. Private references: {len(findings)}.")
    return int(bool(findings))


if __name__ == "__main__":
    raise SystemExit(main())
