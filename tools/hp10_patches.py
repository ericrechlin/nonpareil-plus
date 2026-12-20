# SPDX-License-Identifier: GPL-3.0-only
"""Changes to the HP-10 replacement firmware that make its tape and display match the Owner's
Handbook (00010-90001) and, where noted, a real HP-10. Modified from Tony Nixon's firmware as transcribed by Mike Turner; see
ncd/10/README.md. tools/import_hp10.py applies them to the transcription.

Addresses and branch targets are octal, as in the Woodstock listings. Each change names the words it
replaces, so that a different transcription is refused instead of patched."""

FIELDS = ('p', 'wp', 'xs', 'x', 's', 'm', 'w', 'ms')
ARITHMETIC = {'a<>c': 4, 'c+1': 15, 'c-1': 19, 'shr c': 31}
P_VALUES = (14, 4, 7, 8, 11, 2, 10, 12, 1, 3, 13, 6, 0, 9, 5, 14)
SIMPLE = {'nop': 0o0000, 'binary': 0o0420, 'decimal': 0o1410, 'return': 0o1020,
          'down rotate': 0o1110, 'pick print 6': 0o1660, 'pick print 3': 0o1720,
          'a<>b[w]': 0o0132, 'if p # 13': 0o1154}


def assemble(origin, source, labels=None):
    """The words of source (one instruction per item, 'name:' labels) placed at origin."""
    labels = dict(labels or {})
    address = origin
    for item in source:
        if item.endswith(':'):
            labels[item[:-1]] = address
        else:
            address += 1
    words = []
    for item in source:
        if item.endswith(':'):
            continue
        head, _, tail = item.partition(' ')
        here = origin + len(words)
        if item in SIMPLE:
            words.append(SIMPLE[item])
        elif '[' in item:
            operation, field = item[:-1].split('[')
            words.append(ARITHMETIC[operation] << 5 | FIELDS.index(field) << 2 | 2)
        elif head == 'p':
            words.append(P_VALUES.index(int(tail)) << 6 | 0o074)
        elif head == 'load':
            words.append(int(tail) << 6 | 0o030)
        elif head in ('s1', 's0', 'ifs'):
            words.append(int(tail) << 6 | {'s1': 0o004, 's0': 0o014, 'ifs': 0o024}[head])
        elif head == 'delayed':          # the 256-word page of the next branch
            words.append(int(tail) << 6 | 0o064)
        elif head == 'goto':             # taken when the carry is clear
            words.append((labels[tail] & 0o377) << 2 | 3)
        elif head == 'jsb':
            words.append((labels[tail] & 0o377) << 2 | 1)
        elif head == 'then':             # the second word of a test: a 10-bit address
            words.append(labels[tail] & 0o1777)
        else:
            raise ValueError(f'{here:04o}: unknown instruction {item!r}')
    return words


# (what the Handbook shows, [(address, words replaced, instructions)])
PATCHES = []


def patch(words):
    """The patched firmware: words with every change applied."""
    words = list(words)
    for title, changes in PATCHES:
        for address, old, new in changes:
            found = words[address:address + len(old)]
            if found != list(old):
                raise ValueError(f'{title}: {address:04o} holds {found}, not {list(old)}')
            if len(new) > len(old):
                raise ValueError(f'{title}: {address:04o} takes {len(old)} words, not {len(new)}')
            words[address:address + len(new)] = new
    return words


# --- G CM prints only CM (p. 19) ------------------------------------------------------------
# The CM label went to the shared "label, then number" code at 2176.
PATCHES.append(('G CM prints CM alone', [
    (0o2160, [0o0773], assemble(0o2160, ['goto alone'], {'alone': 0o2366})),
    (0o2366, [0, 0], assemble(0o2366, ['pick print 6', 'goto exit'], {'exit': 0o2050})),
]))

# --- A + after G divide prints + (p. 34) -----------------------------------------------------
# Every divide sets s5, which the next + or - reads as "percent pending"; only an ordinary divide
# clears it again. The constant divide's branch now clears it on its way out.
PATCHES.append(('+ after G divide', [
    (0o1445, [0o0237], assemble(0o1445, ['goto clear'], {'clear': 0o1775})),
    (0o1775, [0, 0, 0], assemble(0o1775, ['s0 5', 'goto on'], {'on': 0o1447}) + [0]),
]))

# --- A repeated + or - after M+ or M- prints the number (p. 36) -------------------------------
# The branch for "the last key was M+ or M-" added without keeping the number or asking for it to
# be printed. It now clears that mark (3133) and joins the ordinary repeat at 1726, which does both.
PATCHES.append(('+ and - after M+ and M-', [
    (0o1663, [0o1701, 0o0624, 0o1042, 0o0664, 0o0555, 0o1653],
     assemble(0o1663, ['delayed 6', 'jsb clear', 'goto repeat', 'nop', 'nop', 'nop'],
              {'clear': 0o3133, 'repeat': 0o1726})),
]))

# --- A chain shows its intermediate results in full (pp. 16, 50) -------------------------------
# s0, otherwise unused, marks a result that x or / has just computed; the display after it is
# formatted as with G 9 (s8), and every display clears the mark.
CHAIN = assemble(0o1336, [
    'computed:', 's1 0', 'delayed 5', 'jsb round', 'delayed 3', 'goto back',
    'show:', 'ifs 2', 'then rounded',      # G x and G / print their result from the display
    'ifs 0', 'then full', 'rounded:', 'delayed 0', 'goto display',
    'full:', 's1 8', 'delayed 0', 'goto display',
    'every:', 's0 0', 'delayed 1', 'jsb format', 'delayed 0', 'goto shown',
], {'round': 0o2506, 'back': 0o1561, 'display': 0o0066, 'format': 0o0400, 'shown': 0o0070})
PATCHES.append(('chain results in full', [
    (0o1336, [0] * len(CHAIN), CHAIN),
    (0o1557, [0o0564, 0o0431], assemble(0o1557, ['delayed 2', 'goto computed'], {'computed': 0o1336})),
    (0o1504, [0o0064, 0o0333], assemble(0o1504, ['delayed 2', 'goto show'], {'show': 0o1343})),
    (0o0066, [0o0164, 0o0001], assemble(0o0066, ['delayed 2', 'goto every'], {'every': 0o1354})),
]))

# --- In DSP, paper advance still advances and G S still prints (a real HP-10) ----------------
# The print routine drops every line when the switch is at DSP (s8 = 0 after 1564). G S enters it
# past that test. The advance key feeds a blank line itself, then does what it did before. 1564
# ends by exchanging A and C, so A waits in C, which the key's own handler clears anyway.
ADVANCE = assemble(0o2720, [
    'a<>c[w]', 'delayed 3', 'jsb mode',
    'ifs 8', 'then done',                 # ALL and PRT advance in the print routine
    'delayed 0', 'jsb wait', 'p 13', 'loop:', 'load 15', 'if p # 13', 'then loop', 'pick print 6',
    'done:', 's0 8', 'delayed 0', 'goto on',
], {'mode': 0o1564, 'wait': 0o0137, 'on': 0o0031})
NUMBER = 0o2720 + len(ADVANCE)
PRINT_DISPLAY = assemble(NUMBER, ['a<>b[w]', 'delayed 3', 'jsb mode', 'delayed 4', 'goto on'],
                         {'mode': 0o1564, 'on': 0o2037})
PATCHES.append(('paper advance and G S in DSP', [
    (0o2720, [0] * len(ADVANCE + PRINT_DISPLAY), ADVANCE + PRINT_DISPLAY),
    (0o0065, [0o0147], assemble(0o0065, ['goto trampoline'], {'trampoline': 0o0375})),
    (0o0375, [0, 0], assemble(0o0375, ['delayed 5', 'goto advance'], {'advance': 0o2720})),
    (0o1330, [0o0464, 0o0151], assemble(0o1330, ['delayed 5', 'jsb number'], {'number': NUMBER})),
]))

# --- G T prints a line 15 wide ---------------------------------------------------------------
# As a real HP-10 does (the line its owner's printer makes); one numeric field holds 12, so three
# more are added with a second one.
PATCHES.append(('G T prints 15 crosshatches', [
    (0o2207, [0o0243], assemble(0o2207, ['goto more'], {'more': 0o2370})),
    (0o2370, [0, 0, 0, 0], assemble(0o2370, ['p 3', 'load 15', 'pick print 3', 'goto exit'],
                                    {'exit': 0o2050})),
]))

# --- The key that clears an Error prints nothing (a real HP-10) ------------------------------
# The clear ended in the ordinary "show and print the result" code, which printed 0.00 +. It now
# formats the zero and goes to the idle loop, clearing the marks the print routine would clear.
QUIET = assemble(0o2750, [
    's0 0', 'delayed 1', 'jsb format', 's0 15', 's0 2', 's0 4', 's0 10', 'delayed 0', 'goto idle',
], {'format': 0o0400, 'idle': 0o0076})
PATCHES.append(('the key that clears an Error prints nothing', [
    (0o2750, [0] * len(QUIET), QUIET),
    (0o1075, [0o0064, 0o0333], assemble(0o1075, ['delayed 5', 'goto quiet'], {'quiet': 0o2750})),
]))
