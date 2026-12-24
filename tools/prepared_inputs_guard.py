#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Guard against host tests silently unregistering when a prepared input goes.

    prepared_inputs_guard.py check BUILD_DIR   the prepared-inputs-registered CTest
    prepared_inputs_guard.py update            rewrite tests/prepared-inputs.txt from
                                               the trees prepared here
    prepared_inputs_guard.py map [INPUT...]    print what each input guards

Most host CTests are registered behind if(EXISTS build/all-calculators/<id>/<id>.kml)
and similar, so a prepared folder that goes missing (a stock skin no longer prepared,
say) does not fail anything: its tests are simply not registered, and the suite gets
smaller. tests/prepared-inputs.txt lists every input a full preparation
(tools/prepare_all.py) makes that the guards read: each <folder>/<id>.kml of
build/calculators, build/all-calculators and build/stamp-calculators, and any other
file of those trees a guard names. The check fails, naming the CMakeLists.txt guards
and the tests each missing input unregisters, when:
  - a prepared tree lacks a listed input, or holds a KML the list lacks (the list
    must follow the preparation, so that a later loss is caught);
  - only some of the three trees are prepared;
  - the build was configured before an input was prepared (its tests are not
    registered until CMake runs again);
  - a CMakeLists.txt guard reads a prepared input the list lacks.
The Android assets copy (android/app/src/main/assets/calculators), when present, must
hold what build/all-calculators holds. With no tree prepared (a clean checkout before
preparation) the check is skipped (exit 77); tools/clean_checkout_gate.sh compares its
discovery counts against tests/clean-checkout-minimum.tsv instead.

The map comes from reading CMakeLists.txt as CMake: commands, if/elseif/else blocks,
foreach over literal lists (unrolled), set/list/string variables, and calls of its
functions. Glob-registered groups (file(GLOB ... build/all-calculators/*/*.kml) and the
loops over them) register a test per prepared skin; they are reported per tree.
"""
import json
import re
import adaptive_only
from prepare_models import stock_art_available
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIST = ROOT / 'tests/prepared-inputs.txt'
CMAKE = ROOT / 'CMakeLists.txt'
TREES = ('build/calculators', 'build/all-calculators', 'build/stamp-calculators')
ANDROID = 'android/app/src/main/assets/calculators'   # a copy of build/all-calculators
SNAPSHOT = 'np-prepared-inputs-at-configure.txt'       # written by CMakeLists.txt
SKIP = 77
GLOB = '\0GLOB:'   # a value made by file(GLOB) over a prepared tree


# --- CMake reading -------------------------------------------------------------------

# Batch registrations (cmake/np_test_batches.cmake): which argument names the batch, the CTest entry.
BATCH_ARG = {'np_batch': 0, 'np_release_batch': 0, 'np_batch_case': 0, 'np_sweep': 1, 'np_sweep_in': 2}


def commands(text):
    """[(name, [args], line)] for every command invocation of a CMake file."""
    out, i, n, line = [], 0, len(text), 1
    ident = re.compile(r'[A-Za-z_][A-Za-z0-9_]*')
    while i < n:
        c = text[i]
        if c == '\n':
            line += 1
            i += 1
        elif c in ' \t\r':
            i += 1
        elif c == '#':
            j = text.find('\n', i)
            i = n if j < 0 else j
        else:
            m = ident.match(text, i)
            if not m:
                raise ValueError(f'CMakeLists.txt:{line}: cannot read {text[i:i + 20]!r}')
            name, start = m.group(0).lower(), line
            i = m.end()
            while text[i] in ' \t':
                i += 1
            if text[i] != '(':
                raise ValueError(f'CMakeLists.txt:{line}: {name} without arguments')
            i += 1
            depth, args, cur = 1, [], None
            while depth:
                c = text[i]
                if c == '"':
                    j, buf = i + 1, []
                    while text[j] != '"':
                        if text[j] == '\\':
                            buf.append(text[j + 1] if text[j + 1] in '"\\$;' else text[j:j + 2])
                            j += 2
                            continue
                        buf.append(text[j])
                        j += 1
                    s = ''.join(buf)
                    line += s.count('\n')
                    cur = (cur or '') + s
                    i = j + 1
                    continue
                if c in ' \t\r\n' or c in '()':
                    if cur is not None:
                        args.append(cur)
                        cur = None
                    if c == '\n':
                        line += 1
                    elif c == '(':
                        depth += 1
                        args.append('(')
                    elif c == ')':
                        depth -= 1
                        if depth:
                            args.append(')')
                    i += 1
                    continue
                if c == '#' and cur is None:
                    j = text.find('\n', i)
                    i = j
                    continue
                cur = (cur or '') + c
                i += 1
            out.append((name, args, start))
    return out


def blocks(cmds):
    """index of each block opener -> index of its closer; if -> its elseif/else indices."""
    close, branches, stack = {}, {}, []
    pairs = {'if': 'endif', 'foreach': 'endforeach', 'function': 'endfunction', 'macro': 'endmacro',
             'while': 'endwhile', 'block': 'endblock'}
    for k, (name, _, line) in enumerate(cmds):
        if name in pairs:
            stack.append(k)
            branches[k] = []
        elif name in ('elseif', 'else'):
            branches[stack[-1]].append(k)
        elif name in pairs.values():
            opener = stack.pop()
            if pairs[cmds[opener][0]] != name:
                raise ValueError(f'CMakeLists.txt:{line}: {name} closes {cmds[opener][0]}')
            close[opener] = k
    return close, branches


class Reader:
    """Evaluate enough of CMakeLists.txt to know which inputs guard which tests."""

    def __init__(self, path=None):
        self.cmds = commands((path or CMAKE).read_text(encoding='utf-8'))
        self.close, self.branches = blocks(self.cmds)
        self.functions = {}
        self.tests = []       # (name, line, frozenset of guard inputs, glob tree or None)
        self.guards = []      # (line, input) for each positive EXISTS of a prepared input
        self.unresolved = []  # (line, text) EXISTS of something under a tree we cannot resolve
        self.run(0, len(self.cmds), {'CMAKE_SOURCE_DIR': '', 'CMAKE_CURRENT_SOURCE_DIR': ''}, (), None, 0)

    @staticmethod
    def expand(s, env):
        for _ in range(8):
            t = re.sub(r'\$\{([A-Za-z0-9_]+)\}', lambda m: env.get(m.group(1), m.group(0)), s)
            if t == s:
                break
            s = t
        return s

    @staticmethod
    def tree_of(path):
        p = path.lstrip('/')
        for t in TREES + (ANDROID,):
            if p.startswith(t + '/'):
                return t, p
        return None, p

    def condition(self, args, env, line):
        found = []
        for k, a in enumerate(args):
            if a != 'EXISTS' or k + 1 >= len(args):
                continue
            if k and args[k - 1] == 'NOT':
                continue
            path = self.expand(args[k + 1], env)
            tree, p = self.tree_of(path)
            if '${' in path:
                if any(t in args[k + 1] or t in path for t in TREES + (ANDROID,)):
                    self.unresolved.append((line, args[k + 1]))
                continue
            if tree:
                found.append(p)
                self.guards.append((line, p))
        return found

    def run(self, i, end, env, guard, glob, depth):
        if depth > 20:
            return
        while i < end:
            name, args, line = self.cmds[i]
            if name == 'if':
                close = self.close[i]
                heads = [i] + self.branches[i]
                for b, h in enumerate(heads):
                    body_end = heads[b + 1] if b + 1 < len(heads) else close
                    hname, hargs, hline = self.cmds[h]
                    inputs = self.condition(hargs, env, hline) if hname != 'else' else []
                    self.run(h + 1, body_end, env, guard + tuple(inputs), glob, depth + 1)
                i = close + 1
                continue
            if name == 'foreach':
                close = self.close[i]
                var, items, tree = args[0], [], glob
                if len(args) > 2 and args[1] == 'IN' and args[2] in ('LISTS', 'ITEMS'):
                    if args[2] == 'ITEMS':
                        items = [self.expand(a, env) for a in args[3:]]
                    else:
                        for v in args[3:]:
                            items += [x for x in env.get(v, '').split(';') if x]
                elif len(args) > 1 and args[1] == 'RANGE':
                    items = ['${' + var + '}']
                else:
                    for a in args[1:]:
                        items += [x for x in self.expand(a, env).split(';') if x]
                # A loop over a prepared-tree glob runs once, on a marker of the tree.
                globs = [x for x in items if x.startswith(GLOB)]
                if globs:
                    tree = globs[0][len(GLOB):]
                    items = [x for x in items if not x.startswith(GLOB)] + globs[:1]
                saved = env.get(var)
                unknown = any('${' in self.expand(a, env) for a in args[1:])
                if not items and unknown:
                    items = ['${' + var + '}']             # a list we cannot know: once, by name
                for item in items:                         # foreach has no scope of its own
                    env[var] = item
                    self.run(i + 1, close, env, guard, tree, depth + 1)
                if saved is None:
                    env.pop(var, None)
                else:
                    env[var] = saved
                i = close + 1
                continue
            if name in ('function', 'macro'):
                self.functions[args[0].lower()] = (args[1:], i + 1, self.close[i])
                i = self.close[i] + 1
                continue
            if name in ('while', 'block'):
                self.run(i + 1, self.close[i], env, guard, glob, depth + 1)
                i = self.close[i] + 1
                continue
            if name in self.functions:
                params, s, e = self.functions[name]
                values = [self.expand(a, env) for a in args]
                local = dict(env)
                for k, p in enumerate(params):
                    local[p] = values[k] if k < len(values) else ''
                local['ARGN'] = ';'.join(values[len(params):])
                self.run(s, e, local, guard, glob, depth + 1)
            elif name == 'set' and args:
                vals = []
                for a in args[1:]:
                    if a in ('CACHE', 'PARENT_SCOPE'):
                        break
                    vals.append(self.expand(a, env))
                value = ';'.join(vals)
                # A value we cannot resolve (CMAKE_BINARY_DIR...) keeps the one we know.
                if '${' not in value or args[0] not in env:
                    env[args[0]] = value
            elif name == 'list' and len(args) >= 3:
                if args[0] == 'APPEND':
                    old = env.get(args[1], '')
                    new = ';'.join(self.expand(a, env) for a in args[2:])
                    env[args[1]] = new if not old else old + ';' + new
                elif args[0] == 'GET' and len(args) >= 4:
                    items = env.get(args[1], '').split(';')
                    try:
                        env[args[3]] = items[int(args[2])]
                    except (ValueError, IndexError):
                        pass
            elif name == 'get_filename_component' and len(args) >= 3:
                value = self.expand(args[1], env)
                if GLOB in value or '${' in value:
                    env[args[0]] = '*'                     # one per prepared skin
                else:
                    path = Path(value)
                    env[args[0]] = {'NAME': path.name, 'NAME_WE': path.name.split('.')[0],
                                    'DIRECTORY': path.parent.as_posix()}.get(args[2], '*')
            elif name == 'string' and len(args) >= 5 and args[0] == 'SUBSTRING':
                value = self.expand(args[1], env)
                if '${' not in value and args[2].isdigit() and args[3].lstrip('-').isdigit():
                    n = int(args[3])
                    env[args[4]] = value[int(args[2]):] if n < 0 else value[int(args[2]):int(args[2]) + n]
            elif name == 'string' and len(args) >= 5 and args[0] == 'REPLACE':
                a, b = self.expand(args[1], env), self.expand(args[2], env)
                env[args[3]] = ''.join(self.expand(x, env) for x in args[4:]).replace(a, b)
            elif name == 'file' and len(args) >= 3 and args[0] in ('GLOB', 'GLOB_RECURSE'):
                skip = {args.index('RELATIVE') + 1} if 'RELATIVE' in args else set()
                pats = [self.expand(a, env) for k, a in enumerate(args[2:], 2)
                        if a not in ('CONFIGURE_DEPENDS', 'RELATIVE') and k not in skip]
                trees = {self.tree_of(p)[0] for p in pats} - {None}
                if trees:
                    env[args[1]] = GLOB + sorted(trees)[0]
                elif not any('${' in p for p in pats):
                    # Source files (pacs/...): glob them, as CMake would.
                    base = None
                    if 'RELATIVE' in args:
                        base = ROOT / self.expand(args[args.index('RELATIVE') + 1], env).lstrip('/')
                    found = []
                    for p in pats:
                        if p != (base and str(base)):
                            for f in sorted(ROOT.glob(p.lstrip('/'))):
                                found.append(f.relative_to(base).as_posix() if base else '/' + f.relative_to(ROOT).as_posix())
                    env[args[1]] = ';'.join(found)
            elif (name == 'add_test' or name in BATCH_ARG) and args:
                # A batch case (cmake/np_test_batches.cmake) runs inside its batch's CTest entry.
                if name in BATCH_ARG:
                    test = args[BATCH_ARG[name]] if len(args) > BATCH_ARG[name] else args[0]
                    if name == 'np_release_batch':
                        test += '-release'
                else:
                    test = args[1] if args[0] == 'NAME' and len(args) > 1 else args[0]
                fed = [a for a in (self.expand(x, env) for x in args) if GLOB in a]
                tree = glob or (fed[0].split(GLOB, 1)[1].split(';')[0] if fed else None)
                name = re.sub(re.escape(GLOB) + r'[^;]*', '*', self.expand(test, env))
                self.tests.append((name, line, frozenset(guard), tree))
            i += 1

    def guarded(self, inp, reduced=False):
        """[(test, line)] registered only when `inp` exists; with reduced=True, those
        also registered without it (a fallback run with less coverage)."""
        seen, also = {}, set()
        for test, line, guard, _ in self.tests:
            if inp in guard:
                seen.setdefault(test, line)
            else:
                also.add(test)
        return sorted(((t, l) for t, l in seen.items() if (t in also) == reduced), key=lambda t: (t[1], t[0]))

    def globbed(self, tree):
        seen = {}
        for test, line, _, glob in self.tests:
            if glob == tree:
                seen.setdefault(test, line)
        return sorted(seen.items(), key=lambda t: t[1])


# --- the inventory -------------------------------------------------------------------

def listed():
    want = {t: set() for t in TREES}
    for raw in LIST.read_text(encoding='utf-8').splitlines():
        line = raw.split('#', 1)[0].strip()
        if line:
            tree, _, inp = line.partition(' ')
            if tree not in want or not inp.strip():
                sys.exit(f'{LIST.relative_to(ROOT)}: cannot read {raw!r}')
            want[tree].add(inp.strip())
    return want


def present(tree, extra):
    """The KMLs one folder down in `tree`, and the other listed or guarded files that exist."""
    base = ROOT / tree
    have = {p.relative_to(base).as_posix() for p in base.glob('*/*.kml')}
    return have | {x for x in extra if (base / x).is_file()}


def update():
    reader = Reader()
    guarded = {}
    for _, p in reader.guards:
        tree, _ = Reader.tree_of(p)
        if tree in TREES:
            guarded.setdefault(tree, set()).add(p[len(tree) + 1:])
    missing = [t for t in TREES if not (ROOT / t).is_dir()]
    if missing:
        sys.exit('prepare first (tools/prepare_all.py): no ' + ', '.join(missing))
    out = ['# Prepared inputs the host tests are registered behind (tools/prepared_inputs_guard.py).',
           '# "TREE INPUT": what a full tools/prepare_all.py makes and the CMakeLists.txt guards',
           '# read. The prepared-inputs-registered CTest fails when a prepared tree lacks one, so',
           '# a test group cannot vanish silently. Removing a line removes that coverage: say so',
           '# in the commit. Regenerate with `tools/prepared_inputs_guard.py update`.']
    for tree in TREES:
        out.append('')
        for inp in sorted(present(tree, guarded.get(tree, ()))):
            out.append(f'{tree} {inp}')
    LIST.write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(f'{LIST.relative_to(ROOT)}: ' + ', '.join(f'{t} {len(present(t, guarded.get(t, ())))}' for t in TREES))


def describe(reader, tree, inp, limit=12):
    tests = reader.guarded(f'{tree}/{inp}')
    lines = sorted({line for line, p in reader.guards if p == f'{tree}/{inp}'})
    where = f'CMakeLists.txt guards at {", ".join(map(str, lines))}' if lines else 'no direct guard'
    names = ', '.join(t for t, _ in tests[:limit]) + (f' and {len(tests) - limit} more' if len(tests) > limit else '')
    text = f'{where}; unregisters {len(tests)} test(s)' + (f': {names}' if tests else '')
    fallback = reader.guarded(f'{tree}/{inp}', reduced=True)
    if fallback:
        text += '; reduces ' + ', '.join(t for t, _ in fallback) + ' to a fallback run'
    if inp.endswith('.kml') and reader.globbed(tree):
        text += '; and its tests in the glob groups ' + ', '.join(
            f'{t} (CMakeLists.txt:{l})' for t, l in reader.globbed(tree))
    return text


def android_expected(expected):
    """The Android assets copy holds what the packages ship: with
    adaptive_only.SHIP_ADAPTIVE_ONLY (0.16) only the adaptive
    folders, the appearance variants, models.json and the modules,
    not the bitmap skins."""
    if not adaptive_only.SHIP_ADAPTIVE_ONLY:
        return expected
    manifest = ROOT / 'build/all-calculators/models.json'
    variants = adaptive_only.variant_folders(json.loads(manifest.read_text())) if manifest.is_file() else frozenset()
    return {inp for inp in expected if adaptive_only.shipped(inp, variants)}


def check(build):
    reader = Reader()
    want = listed()
    failures, notes = [], []
    # Every guard on a prepared input is listed (the list follows CMakeLists.txt).
    for line, p in sorted(set(reader.guards)):
        tree, _ = Reader.tree_of(p)
        inp = p[len(tree) + 1:]
        if tree == ANDROID:
            if inp not in android_expected(want['build/all-calculators']):
                failures.append(f'CMakeLists.txt:{line} registers tests behind {p}, which the Android copy '
                                'never holds (it ships only the adaptive faces): the tests can never run')
                continue
            tree = 'build/all-calculators'
        if inp not in want[tree]:
            failures.append(f'CMakeLists.txt:{line} registers tests behind {p}, which {LIST.relative_to(ROOT)} '
                            f'does not list (tools/prepared_inputs_guard.py update)')
    for line, text in reader.unresolved:
        failures.append(f'CMakeLists.txt:{line}: cannot tell which prepared input EXISTS "{text}" reads; '
                        'teach tools/prepared_inputs_guard.py, or name the path')
    prepared = [t for t in TREES if (ROOT / t).is_dir()]
    if not prepared:
        notes.append('no prepared tree (tools/prepare_all.py not run): '
                     f'{len({t for t, _, g, gl in reader.tests if g or gl})} guarded tests are not registered')
    elif len(prepared) < len(TREES):
        for t in TREES:
            if t not in prepared:
                failures.append(f'{t} is not prepared while {", ".join(prepared)} are: '
                                'its guarded tests are not registered (tools/prepare_all.py prepares all three)')
    at_configure = None
    snap = Path(build) / SNAPSHOT
    if snap.is_file():
        at_configure = set(snap.read_text(encoding='utf-8').split())
    else:
        failures.append(f'{snap}: missing (CMakeLists.txt writes it at configure; reconfigure)')
    for tree in prepared + ([ANDROID] if (ROOT / ANDROID).is_dir() else []):
        expected = want['build/all-calculators' if tree == ANDROID else tree]
        if tree == ANDROID:   # the APK's copy: what a package ships (tools/adaptive_only.py)
            expected = android_expected(expected)
        elif not stock_art_available(ROOT):
            if tree == 'build/calculators':
                expected = set()
            else:
                # Firmware remains at its original location. Only the stock and
                # rotated bitmap KML fixtures disappear from the source archive.
                expected = {inp for inp in expected if not inp.endswith('.kml')
                            or inp.split('/')[0] != Path(inp).stem
                            and not inp.split('/')[0].endswith(('-landscape', '-portrait', '-later'))}
        have = present(tree, expected)
        for inp in sorted(expected - have):
            failures.append(f'{tree}/{inp} is missing: {describe(reader, tree, inp)}')
        for inp in sorted(have - expected):
            failures.append(f'{tree}/{inp} is prepared but not listed in {LIST.relative_to(ROOT)} '
                            '(tools/prepared_inputs_guard.py update), so its loss would go unnoticed')
        if at_configure is not None:
            stale = sorted(inp for inp in have & expected if f'{tree}/{inp}' not in at_configure)
            if stale:
                failures.append(f'{tree}: {len(stale)} input(s) were prepared after CMake last ran '
                                f'({", ".join(stale[:6])}{" ..." if len(stale) > 6 else ""}); their tests are '
                                'not registered until you reconfigure (cmake -S . -B BUILD)')
    if (ROOT / ANDROID).is_dir() is False:
        notes.append(f'{ANDROID} absent (optional; the gate prepares it)')
    for n in notes:
        print('NOTE', n)
    for f in failures:
        print('FAIL', f)
    guarded = len({t for t, _, g, gl in reader.tests if g or gl})
    if failures:
        print(f'FAIL: {len(failures)} problem(s); {guarded} tests are registered behind prepared inputs')
        return 1
    if not prepared:
        print('SKIP: nothing prepared; tools/clean_checkout_gate.sh checks clean-checkout counts')
        return SKIP
    print(f'PASS: {sum(len(v) for v in want.values())} listed inputs present and registered; '
          f'{guarded} tests are registered behind them')
    return 0


def main(argv):
    if argv[:1] == ['check'] and len(argv) == 2:
        return check(argv[1])
    if argv == ['update']:
        update()
        return 0
    if argv[:1] == ['map']:
        reader = Reader()
        want = listed()
        for tree in TREES:
            for inp in sorted(want[tree]):
                if not argv[1:] or f'{tree}/{inp}' in argv[1:]:
                    print(f'{tree}/{inp}: {describe(reader, tree, inp, limit=1000)}')
        return 0
    sys.exit(__doc__)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
