#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The face renderer stays C89: Visual C++ 6 builds it too (the Emu+ programs for Windows).

    python3 tools/check_face_c89.py [--cc gcc]

Compiles native/face.c and native/face_raster.c as their users do (NP_FACE_EMBED) in strict C89, with
the standard headers and with the stand-ins Visual C++ 6 gets (native/face_compat.h). The sources are
preprocessed first, which drops comments: stb_truetype.h writes //, which Visual C++ 6 accepts.
What only Nonpareil itself compiles (#ifndef NP_FACE_EMBED) may use what it likes.

A C++ program that includes the headers has to see the structs as the C files lay them out, also with the
stand-ins, whose bool is an int: their sizes are compared.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


SIZES = """#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "face.h"
#include "face_raster.h"
#ifdef __cplusplus
}
static bool one_byte[sizeof(bool) == 1 ? 1 : -1];   /* the program's own bool is C++'s again */
#endif
int main(void) {
#ifdef __cplusplus
  (void)one_byte;
#endif
  printf("%d %d %d\\n", (int)sizeof(np_face_layout), (int)sizeof(np_face_draw), (int)sizeof(np_face_printer));
  return 0;
}
"""


PRINTF = """#include "face_compat.h"
int main(void) {
  char text[8];
  int fit = snprintf(text, sizeof text, "%s-%d", "ab", 12), cut;
  if (fit != 5 || strcmp(text, "ab-12")) return 1;
  cut = snprintf(text, sizeof text, "%s", "longer than the buffer");
  return cut < (int)sizeof text || strcmp(text, "longer ");
}
"""


def printing_runs(cc, root):
    """The stand-in snprintf() writes its text and returns, on this system too."""
    with tempfile.TemporaryDirectory() as folder:
        source, program = Path(folder) / 'printf.c', Path(folder) / 'printf'
        source.write_text('#include <string.h>\n' + PRINTF)
        result = subprocess.run([cc, '-std=gnu89', '-DNP_FACE_C89_SHIMS', f'-I{root / "native"}', str(source),
                                 '-o', str(program), '-lm'], capture_output=True, text=True)
        if result.returncode:
            print('\n'.join(result.stderr.splitlines()[:6]))
            return False
        return subprocess.run([str(program)]).returncode == 0


def struct_sizes(cc, root, language, extra):
    """The sizes of the structs in a C or C++ program, or the compiler's message."""
    with tempfile.TemporaryDirectory() as folder:
        source, program = Path(folder) / 'sizes.txt', Path(folder) / 'sizes'
        source.write_text(SIZES)
        result = subprocess.run([cc, '-x', language, '-std=' + {'c': 'gnu89', 'c++': 'gnu++98'}[language], '-w',
                                 '-DNP_FACE_EMBED', *extra, f'-I{root / "native"}', str(source), '-o', str(program)],
                                capture_output=True, text=True)
        if result.returncode:
            return '\n'.join(result.stderr.splitlines()[:6])
        return subprocess.run([str(program)], capture_output=True, text=True, check=True).stdout.strip()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='cc')
    parser.add_argument('--root', default=ROOT, type=Path)
    args = parser.parse_args()
    failed = 0
    for name in ('face.c', 'face_raster.c'):
        for extra in ([], ['-DNP_FACE_C89_SHIMS']):
            flags = ['-std=gnu89', '-DNP_FACE_EMBED', '-DNDEBUG', *extra]
            source = subprocess.run([args.cc, '-E', *flags, f'-I{args.root / "native"}', f'-I{args.root / "third_party"}',
                                     str(args.root / 'native' / name)], capture_output=True)
            result = source if source.returncode else subprocess.run(
                [args.cc, '-x', 'cpp-output', '-std=gnu89', '-pedantic-errors', '-Werror=declaration-after-statement',
                 '-fsyntax-only', '-'], input=source.stdout, capture_output=True)
            if result.returncode:
                failed += 1
                print(f'FAIL {name} {" ".join(extra)}')
                print('\n'.join(result.stderr.decode('utf-8', 'replace').splitlines()[:12]))
    for extra in ([], ['-DNP_FACE_C89_SHIMS']):
        c, cpp = (struct_sizes(args.cc, args.root, language, extra) for language in ('c', 'c++'))
        if c != cpp or not c.replace(' ', '').isdigit():
            failed += 1
            print(f'FAIL structs in C and C++ {" ".join(extra)}\nC: {c}\nC++: {cpp}')
    if not printing_runs(args.cc, args.root):
        failed += 1
        print('FAIL snprintf() of the stand-ins')
    print(f'{failed} failure(s)' if failed else 'PASS', 'face renderer in C89')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
