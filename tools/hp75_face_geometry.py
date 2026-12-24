# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-75C keyboard, display and case, measured on Eric Rechlin's photograph.

The Photo face (tools/photo_faceplates.py) reads its key hit areas and display rectangle here, and
the keyboard overlays (tools/make_hp75_overlays.py) their keys. The default face
(pacs/adaptive/faces/75c-adaptive) has the same layout and legend placement.

Coordinates are pixels of the photograph, "HP 75C.png" at Real Calcs commit PHOTO_REVISION
(1662 x 832). The photograph is square-on: the keyboard frame's top and bottom lines are level
and its sides plumb to within a pixel, so it needs no perspective correction. Outside the
calculator it is #7f7f7f, the transparent color of the faces.

Key boxes are each key's dark top, found by thresholding the photograph (luminance below 28,
closed and opened by three and two pixels) and taking connected components: 64 keys in five
level rows, and the space bar under the keyboard. Legend sizes are the photograph's ink
heights. Key codes are this table: Emu75's physical keyboard
matrix codes, with codes above 0x7F for the modifiers.
"""
from dataclasses import dataclass

PHOTO = 'HP 75C.png'
PHOTO_REVISION = '752830c5fe05eccd64c109a64a659dac29b870b9'
PHOTO_BLOB = 'afd5c668352349dc262c8f6a9ea679bcd55595ea'
SIZE = (1662, 832)
CLEAR = (127, 127, 127)

# keymap.md v3: Emu75's toPhyKey tab_kb values (hex); SHIFT and CTL above 0x7F (the ROM reads them
# as status bits); LOCK is the matrix's 0x48, which the ROM translates to function code 0x8C.
CODES = {
    'ATTN': 0x70, 'TIME': 0x78, 'APPT': 0x73, 'EDIT': 0x7B, 'UP': 0x77, 'DOWN': 0x7F,
    'LEFT': 0x71, 'RIGHT': 0x79, 'I/R': 0x75, 'FET': 0x7D, 'DEL': 0x2D, 'CLR': 0x25,
    'RUN': 0x0B, 'TAB': 0x2B, 'BACK': 0x27, 'RTN': 0x17, 'SPACE': 0x07,
    '0': 0x29, '1': 0x68, '2': 0x63, '3': 0x6B, '4': 0x67, '5': 0x6F, '6': 0x61, '7': 0x69,
    '8': 0x65, '9': 0x6D, '*': 0x23, '+': 0x2F, ',': 0x3D, '-': 0x21, '.': 0x08, '/': 0x03,
    ';': 0x13, '=': 0x1B,
    'A': 0x43, 'B': 0x31, 'C': 0x37, 'D': 0x47, 'E': 0x5B, 'F': 0x4F, 'G': 0x41, 'H': 0x49,
    'I': 0x55, 'J': 0x45, 'K': 0x4D, 'L': 0x18, 'M': 0x35, 'N': 0x39, 'O': 0x5D, 'P': 0x28,
    'Q': 0x58, 'R': 0x57, 'S': 0x4B, 'T': 0x5F, 'U': 0x59, 'V': 0x3F, 'W': 0x53, 'X': 0x3B,
    'Y': 0x51, 'Z': 0x33,
    'SHIFT': 0x80, 'CTL': 0x81, 'LOCK': 0x48,
    # The right SHIFT: the hardware's one shift line, but a face and a KML need a code per key
    # (keymap.md v2).
    'SHIFT_R': 0x83,
}


@dataclass(frozen=True)
class Key:
    name: str            # the key's entry in CODES
    box: tuple           # x, y, w, h of its dark top
    legend: str          # what the cap prints ('' for the space bar)
    ink: str = 'white'   # the cap legend's ink: white, orange (SHIFT) or blue (CTL)
    shifted: str = ''    # the legend printed on the panel above the key
    shifted_ink: str = 'orange'

    @property
    def code(self):
        return CODES[self.name]


# Rows: the top of the dark caps, their height, and per key its left edge and width.
ROWS = (
    (287.5, 51.5), (370, 51), (452, 52), (535, 51), (617.5, 51.5),
)
_LAYOUT = (
    # The top row: function keys, narrower than the rest.
    [('ATTN', 76, 64, 'ATTN'), ('TIME', 167, 63, 'TIME'), ('APPT', 257, 64, 'APPT'),
     ('EDIT', 348, 64, 'EDIT'), ('UP', 439, 64, '↑'), ('DOWN', 530, 64, '↓'),
     ('LEFT', 622, 63, '←'), ('RIGHT', 712, 64, '→'), ('I/R', 803, 64, 'I/R'),
     ('FET', 894, 64, 'FET'), ('DEL', 986, 63, 'DEL'), ('CLR', 1076, 63, 'CLR')],
    [('1', 117, 84, '1', '!'), ('2', 233, 84, '2', '"'), ('3', 348, 84, '3', '#'),
     ('4', 464, 84, '4', '$'), ('5', 580, 84, '5', '%'), ('6', 696, 84, '6', '&'),
     ('7', 812, 83, '7', "'"), ('8', 928, 83, '8', '('), ('9', 1043, 84, '9', ')'),
     ('0', 1159, 83, '0', '['), ('-', 1274, 84, '−', ']'), ('+', 1390, 84, '+', '@'),
     ('BACK', 1505, 84, 'BACK', 'ESC')],
    [('CTL', 75, 65, 'CTL'), ('Q', 168, 85, 'Q'), ('W', 284, 85, 'W'), ('E', 400, 84, 'E'),
     ('R', 516, 84, 'R'), ('T', 632, 84, 'T'), ('Y', 748, 84, 'Y'), ('U', 864, 84, 'U'),
     ('I', 979, 84, 'I'), ('O', 1095, 84, 'O'), ('P', 1211, 83, 'P'),
     ('*', 1326, 84, '*', '^'), ('TAB', 1442, 84, 'TAB')],
    [('LOCK', 75, 85, 'LOCK'), ('A', 191, 85, 'A'), ('S', 307, 84, 'S'), ('D', 423, 84, 'D'),
     ('F', 539, 84, 'F'), ('G', 655, 84, 'G'), ('H', 771, 83, 'H'), ('J', 886, 84, 'J'),
     ('K', 1002, 84, 'K'), ('L', 1118, 83, 'L'), (';', 1233, 84, ';', ':'),
     ('=', 1349, 84, '='), ('RTN', 1465, 83, 'RTN')],
    [('SHIFT', 116, 85, 'SHIFT'), ('Z', 233, 84, 'Z'), ('X', 349, 84, 'X'), ('C', 464, 84, 'C'),
     ('V', 580, 84, 'V'), ('B', 696, 84, 'B'), ('N', 812, 84, 'N'), ('M', 928, 84, 'M'),
     (',', 1043, 84, ',', '<'), ('.', 1159, 84, '.', '>'), ('/', 1274, 84, '/', '?'),
     ('SHIFT_R', 1390, 84, 'SHIFT'), ('RUN', 1506, 84, 'RUN')],
)
INKS = {'SHIFT': 'orange', 'SHIFT_R': 'orange', 'CTL': 'blue'}
SHIFTED_INKS = {'BACK': 'blue'}   # ESC is the CTL legend of BACK, printed in blue


def _keys():
    for (top, height), row in zip(ROWS, _LAYOUT, strict=True):
        for name, x, w, legend, *shifted in row:
            yield Key(name, (x, top, w, height), legend, INKS.get(name, 'white'),
                      shifted[0] if shifted else '', SHIFTED_INKS.get(name, 'orange'))
    # The space bar, alone in a recess below the keyboard frame, centered in it top to bottom
    # (the photograph's black is 733-795).
    yield Key('SPACE', (464, 733, 548, 62), '')


KEYS = tuple(_keys())
# The silver ring round the keyboard: its corners rounded, outside and in.
RING_RADII = (6, 3)
# Just outside it, a thin dark line with square corners on its left, bottom and right (the photograph's x 50 and 1608, y 689): left, right and bottom edges, and its width.
KEYBOARD_OUTLINE = (50, 1610, 690, 2)
# Each key box above is the black the photograph shows: the cap and the hole it sits in. The cap
# is this far inside it (left, top, right, bottom): a Classic cap's hole reaches 4 beyond it on
# three sides and 6 below (x - 4, y - 4, w + 8, h + 10).
CAP_INSET = (4, 4, 4, 6)
# The dark recess around the space bar: down to just above the rim, where the front's plane
# changes, the space bar centered in it.
SPACE_RECESS = (432, 712, 614, 104)

# Legend ink heights in photo pixels: the cap height of a key's lettering, of the top row's
# smaller lettering and of the shifted legends above the keys. A shifted legend's middle stands
# SHIFTED_CENTER pixels above the top of its key. A symbol on a key is fitted to its ink box in
# the photograph (width, height), centered on the cap's crown, where the photograph has it.
CAP_LETTER = 16.5
TOP_ROW_LETTER = 15.5
SHIFTED_LETTER = 13.5
SHIFTED_CENTER = 13
SYMBOL_INK = {
    '\u2191': (10, 16), '\u2193': (10, 15), '\u2190': (14, 8), '\u2192': (14, 10),
    '\u2212': (16, 3), '+': (19, 17), '*': (16, 19), ';': (6, 20), '=': (13, 9),
    ',': (6, 12), '.': (6, 5), '/': (14, 19),
}
QUOTE_INK = (11, 10)      # the shifted 2's double quote: two straight strokes

# The case.
BODY = (3, 18, 1652, 812)                 # the calculator's outline, without its raised rear
REAR = (176, 0, 958, 18)                  # the raised rear edge, behind the display panel
# The raised rear edge is lower down on the back than the plastic across the top: the top's
# edge shades it along their join (y 11-18), and its slanted ends show as darker side walls.
REAR_SHADOW = 7
REAR_END = 6
PANEL = (50, 36, 1561, 233)               # the champagne panel around the display
KEYBOARD = (57, 270, 1547, 415)           # the silver frame around the keyboard (outer edge)
GLASS = (198, 94, 914, 106)               # the LCD glass inside its frame
GLASS_FRAME = (185, 78, 940, 136)         # the recessed frame around the glass
# The nameplate, set into a recess in the panel: a black bezel holding two separate light
# plates, the left with the HP logo (a black block) and HEWLETT PACKARD, the right with 75C,
# both printed dark.
# The recess: shaded at the top, lit at the bottom, as deep below the bezel as above it.
# Its floor shows as much above the bezel as below.
NAMEPLATE = (1285, 134, 296, 72)
NAMEPLATE_FLOOR = (1291, 141, 284, 58)
NAMEPLATE_EDGE = 7                        # the shaded top edge and the lit bottom lip, each
NAMEPLATE_BEZEL = (1296, 145, 275, 50)
NAMEPLATE_PLATES = ((1302, 150, 188, 41), (1499, 150, 66, 41))
# The HP logo block and HEWLETT PACKARD: 1979 mark and wordmark (third_party/emblems),
# its top left here and this tall; the photograph has it 1315-1478 wide, as the artwork is.
NAMEPLATE_WORDMARK = (1315, 154, 32)
NAMEPLATE_MODEL = (1532, 170.5)           # the middle of 75C
NAMEPLATE_MODEL_LETTER, NAMEPLATE_MODEL_WIDTH = 20.5, 52
# The card reader, at the front right: a card slides in at the slot from the left and leaves by
# the exit on the case's right side. Its recess is shaded along the top, and HP engraved a
# triangle pointing into the slot.
CARD_SHADOW = (1300, 706, 59, 5)          # the recess's top edge in shade
CARD_SLOT = (1344, 707, 15, 63)           # the slot: black, its left wall in shade
CARD_MARK = ((1311, 713), (1336, 735), (1311, 757))   # the engraved triangle
CARD_EXIT = (1630, 703, 10, 76)           # the exit groove on the right side, black at its ends
# The textured plastic beside the panel and keyboard runs from just below the top edge.
SIDE_TOP = 24
# The panel's lower edge: its brushed face ends this far above the keyboard ring
# in a sharp turn, shaded dark, and the face below it angles down to the ring, darker brown,
# its last few pixels in shade (the photograph: 238-246 the turn, 246-263 the angled face).
PANEL_TURN = (31, 8, 6)                   # the angled part's height, the turn's, the shade's
# The textured plastic's left and right edges. Beyond them the case's sides turn back: on the
# left in shade; on the right lit, after a shadowed crease in line with the card's exit
# (the two sides roughly symmetrical, as the photograph has them).
FRONT_X = (36, 1627)
RIGHT_CREASE = (1627, 4)                  # the crease's left edge and width
RIGHT_SIDE = (1631, 1655)                 # the lit right side, from the crease to the edge
# The textured front below the keyboard has two planes: the keyboard's, and an angled one below
# it that starts a third of the way up the space bar, down to the lit rim along the bottom.
_SPACE = KEYS[-1].box
FRONT_CREASE = _SPACE[1] + _SPACE[3] * 2 / 3
FRONT_RIM = (818, 10)                     # the rim's top and height

# The LCD inside the glass: 32 cells of an apparent 5 x 9 dots (Service Manual, paragraph 2-25:
# the eighth row extended down for descenders and the underline, which is a ninth) at a pitch of
# 6 dot columns, "matrix 192 9", centered in the glass, and the four annunciators (1 BATT,
# 2 ERROR, 3 PRGM, 4 APPT) in a row below it. A dot is 4 x 5 pixels: the face format wants whole
# design pixels per dot. The photograph shows the LCD off, so neither the size of the characters nor where
# the annunciators sit is in it: both are assumptions for a later reader to correct.
MATRIX = (192, 9)
DISPLAY = (271, 114, 768, 45)
ANNUNCIATORS = (
    (1, 'BATT', (275, 167, 44, 16)),
    (2, 'ERROR', (339, 167, 56, 16)),
    (3, 'PRGM', (415, 167, 52, 16)),
    (4, 'APPT', (487, 167, 50, 16)),
)
ANNUNCIATOR_LETTER = 10
