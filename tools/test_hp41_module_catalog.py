#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every bundled third-party HP-41
module on the real 41C, 41CV and 41CX, one module and model per process
(tests/hp41_module_catalog.c). Forth-41 on the 41CX is
installed with its second page at 07, where the CX has room for it.

    python3 tools/test_hp41_module_catalog.py --binary np-hp41-module-catalog-test
        --models build/all-calculators [--output DIR]

The mode is what CATALOG 2 does with the module plugged in, as observed on the
calculator ROMs (doc/native/hp41-third-party-modules.md):

  os            the HP-41C/CV catalog lists each ROM page's header, then its functions.
  blocks        the HP-41CX catalog lists, until R/S, the names too long for XEQ (more
                than seven characters) as headers, and ENTER^ on one lists the functions
                after it. The CCD module replaces CATALOG 2 with one that works this
                way on every model.
  blocks-empty  the HP-41CX lists SandMath's two headers, but no function after
                ENTER^ on either (on the HP-41C/CV all 128 are listed).
  replaced      the OS/X module replaces CATALOG 2 with its own, which lists
                nothing from the module. Its functions are still reached by name.
  none          Library 4 has no XROM page, so it has no catalog line.

With ",private" appended (41Z Complex on every model) the test expects PRGM mode
to show PRIVATE: turned on with the module in, the calculator shows "NO LIBRARY"
(with Library 4 also in, "NO CX/OS") and its program memory is private, so no
XEQ can be keyed into a program; the function name is tried from the keyboard.

A module's own ROM code runs at power-on and at power-off. When the core meets
an instruction it does not define it reports "illegal opcode xxx at aaaa", and
the run fails unless the report is one the module is known for (KNOWN below):
remove a module's entry once the core defines its instruction.

Every output is kept under --output (a temporary directory when omitted).
"""
import argparse
import subprocess
import contextlib
import sys
import tempfile
import re
from pathlib import Path

from prepare_models import standard_modules

MODELS = ('41c', '41cv', '41cx')
# The modules this test was written for, the 34 third-party modules bundled
# first, then a sample of those converted from systemyde's 41CL ROM images
# (one, two, three and four pages, a bank-switched one, an
# HP module and two newer revisions), and three that keep the test's own
# keying honest: TS403 (the ROM takes over half a second to look up an XEQ name
# in its four FATs), DIST7 (labels that CATALOG 2 draws with the starburst,
# and two headers that differ only in a "-") and AUTOSTRT (CATALOG 2
# leaves the program pointer in its user-code ROM on the 41C/CV); then three of
# the settled question rows (Forecast Module 3, HEPAX Plus, the Kraus
# book). Every bundled module, these and those added from hp41.org's module
# library, is loaded by tests/hp41_module_load.c (ctest hp41-module-load).
MODULES = ('41Z_BS_2X2.MOD', 'ADV-APP.MOD', 'AECROM.MOD', 'ALGEBRA.MOD', 'ALPHA.MOD', 'ASSEMBLER3.MOD',
           'ASTRO10000.mod', 'CCD.MOD', 'CHESS.MOD', 'DAVID.MOD', 'EXT-IL.MOD', 'FORTH.MOD', 'FUNSTUFF.MOD',
           'HEPAX.MOD', 'ICEBOX.MOD', 'LIBRARY4.MOD', 'MAHJONG.MOD', 'NEXT.MOD', 'OSX_BS4X.MOD', 'PANAME.MOD',
           'POLYN_8K.MOD', 'POWER_CL.MOD', 'PPC.MOD', 'QUATERNION.MOD', 'RAMPAGX4.MOD', 'RUBIKS.MOD',
           'SANDBOX.MOD', 'SMATH44_4x4.MOD', 'SNDMATRX4_BS.MOD', 'SKWIDBC.MOD', 'SUDOKU.MOD', 'TBOX4_L4.MOD',
           'UNITCONV.MOD', 'ZENROM.MOD') + \
    ('CONTOUR.MOD', 'EQN_LIB.MOD', 'EXTIO-1A.MOD', 'HELICOP.MOD', 'JARRET.MOD', 'LAPLACE.MOD', 'LOGPAC.MOD',
     'MATH.MOD', 'MORTAR120.MOD', 'TVM_1E.MOD') + \
    ('TS403.MOD', 'DIST7.MOD', 'AUTOSTRT.MOD') + \
    ('FCAST3.MOD', 'HPX_PLUS.MOD', 'KRAUS.MOD', 'HepaxAdv.mod', 'HEP-MEM.MOD', 'HEP-2MEM.MOD')

# What the core reports of a module's own code, as "illegal opcode xxx at aaaa"
# lines; the page digit of the address follows the port. AECROM counts 1004
# down in C with the word 0x3EC in the loop (page 8 offset 0xBD) whenever the
# calculator is turned off or on with it in; the 41Z executes 0x034 at 0x69E of
# its upper page at power-on.
KNOWN = {
    'AECROM.MOD': re.compile(r'^illegal opcode 3ec at [0-9a-f]0bd$'),
    '41Z_BS_2X2.MOD': re.compile(r'^illegal opcode 034 at [0-9a-f]69e$'),
}


def mode(module, model):
    if module == 'OSX_BS4X.MOD':
        return 'replaced'
    if module in ('LIBRARY4.MOD', 'HEP-MEM.MOD', 'HEP-2MEM.MOD'):
        return 'none'
    if module == 'SMATH44_4x4.MOD' and model == '41cx':
        return 'blocks-empty'
    private = ',private' if module == '41Z_BS_2X2.MOD' else ''
    if module == 'CCD.MOD' or model == '41cx':
        return 'blocks' + private
    return 'os' + private


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--default-faces', action='store_true', help='use the Default model KMLs')
    parser.add_argument('--models', type=Path, required=True, help='build/all-calculators')
    parser.add_argument('--output', type=Path, help='where to keep each run\'s output')
    subset = parser.add_mutually_exclusive_group()
    subset.add_argument('--exclude', nargs='+', help='skip the modules already covered by the sample')
    subset.add_argument('--only', nargs='+', help='the module files to run (default: all catalog fixtures)')
    args = parser.parse_args()
    modules = [(file, name) for part, file, name, title in standard_modules() if file in MODULES]
    if len(modules) != len(MODULES):
        raise SystemExit('Not bundled: ' + ', '.join(sorted(set(MODULES) - {file for file, name in modules})))
    selected = args.only or args.exclude
    if selected:
        unknown = set(selected) - {file for file, name in modules}
        if unknown:
            raise SystemExit('Not one of the modules this test runs: ' + ', '.join(sorted(unknown)))
        modules = [m for m in modules if (m[0] in selected) == bool(args.only)]
    with contextlib.ExitStack() as stack:
        output = args.output
        if output is None:   # each run's output is still written, and shown when the run fails
            output = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='np-module-catalog-')))
        output.mkdir(parents=True, exist_ok=True)
        failures = []
        for file, name in modules:
            for model in MODELS:
                scratch = output / f'{model}-{file}'
                scratch.mkdir(parents=True, exist_ok=True)
                kind = mode(file, model)
                folder = f'{model}-adaptive' if args.default_faces else model
                run = subprocess.run([str(args.binary.resolve()), str((args.models / folder / f'{model}.kml').resolve()),
                                      str((args.models / 'modules' / file).resolve()), kind, str(scratch.resolve())],
                                     capture_output=True, text=True, errors='replace', timeout=900)
                text = run.stdout + run.stderr
                (scratch / 'run.log').write_text(text)
                # The core's report of an instruction it does not define must be the module's known one.
                reported = [line for line in text.splitlines() if 'illegal opcode' in line]
                known = KNOWN.get(file)
                ok = run.returncode == 0 and run.stdout.rstrip().endswith(f'PASS {name} on the {model}') \
                    and all(known and known.match(line) for line in reported)
                print(f'{"PASS" if ok else "FAIL"} {name} ({file}) on the {model}: {kind}'
                      + (f', {len(reported)} reports of its known undefined instruction' if ok and reported else ''),
                      flush=True)
                if not ok:
                    failures.append(f'{name} on the {model}')
                    print('\n'.join(text.splitlines()[-12:]), flush=True)
        print(f'{len(modules) * len(MODELS) - len(failures)} of {len(modules) * len(MODELS)} runs pass'
              + ('' if not failures else '; failed: ' + ', '.join(failures)))
        return 1 if failures else 0



if __name__ == '__main__':
    sys.exit(main())
