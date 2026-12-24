# SPDX-License-Identifier: GPL-2.0-or-later
"""Control measurements on the pinned Real Calcs photographs.

Coordinates use a 400-pixel-wide preview (600 for Voyager and Topcat).
Each key bank gives its first/last key centers, row centers, and the height
of a single key. The KML supplies the spacing within each row and the
proportions of double-width or double-height keys.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Bank:
    rows: tuple
    first: tuple
    last: tuple
    height: int
    # Optional measured centers for irregular rows, in left-to-right order.
    centers: dict | None = None
    width_scale: float = 1.0
    row_heights: dict | None = None
    # First column of the numeric row onward (row index, operator width).
    first_width: tuple | None = None


@dataclass(frozen=True)
class Photo:
    display: tuple
    banks: tuple
    paper: tuple = ()
    feed: tuple = ()
    card: tuple = ()
    width: int = 400
    lcd: bool = False


PHOTOS = {
    '01': Photo((32, 151, 368, 197),
                (Bank((252, 291, 332, 373), (76,)*4, (322,)*4, 26),)),
    '10': Photo((54, 250, 349, 299),
                (Bank((387, 448, 508, 568, 628, 687), (71,)*6, (334,)*6, 34,
                      {2: (79, 162, 245, 328), 3: (79, 162, 245, 328),
                       4: (79, 162, 245, 328), 5: (120, 246)}),),
                (61, 46, 236, 157)),
    '19c': Photo((53, 250, 350, 297),
                 (Bank((388, 449, 507, 567, 627, 686), (64,)*6, (333,)*6, 34,
                       {1: (91, 174, 227, 280, 334),
                        2: (65, 134, 205, 276, 333), 3: (65, 134, 205, 276, 333),
                        4: (65, 134, 205, 276, 333), 5: (65, 134, 205, 276, 333)}),),
                 (65, 42, 239, 150)),
}

# Width measured between the glass edges through the middle of each photo.
# Include the upper shadow inside the opening so vertical placement uses
# the outer glass even when the lit-looking portion is visibly shorter.
for model, first, last, rows, display in (
    ('10c', 59, 542, (146, 205, 265, 324), (107, 27.5, 392, 87)),
    ('11c', 60, 543, (146, 205, 265, 325), (110, 26, 393.5, 86)),
    ('12c', 60, 543, (147, 206, 266, 326), (107.5, 25.5, 394, 86)),
    ('15c', 59, 542, (146, 205, 265, 325), (109, 26.5, 392.5, 86.5)),
    ('16c', 60, 544, (148, 207, 267, 326), (108, 27, 393, 87.5)),
):
    PHOTOS[model] = Photo(display, (Bank(rows, (first,)*4, (last,)*4, 35),), width=600, lcd=True)


def woodstock(rows, display):
    return Photo(display,
                 (Bank(rows, (65, 65, 99, 66, 65, 65, 65), (334,)*7, 39),))


PHOTOS.update({
    '21': woodstock((213, 289, 363, 439, 515, 590, 666), (44, 65, 352, 101)),
    '22': woodstock((211, 284, 360, 435, 509, 583, 658), (47, 65, 349, 99)),
    '25': woodstock((212, 287, 362, 438, 513, 587, 662), (45, 65, 353, 100)),
    '25c': woodstock((213, 288, 362, 438, 513, 589, 664), (46, 66, 353, 101)),
    '27': woodstock((213, 288, 363, 438, 513, 588, 663), (45, 65, 353, 100)),
    '29c': woodstock((212, 287, 361, 437, 512, 587, 662), (45, 65, 353, 101)),
})

for model, first, last, y in (
    ('31e', 77, 323, 266),
    ('32e', 77, 324, 266),
    ('33c', 78, 323, 262),
    ('33e', 78, 324, 265),
    ('34c', 76, 324, 265),
    ('37e', 77, 324, 266),
    ('38c', 77, 324, 264),
    ('38e', 77, 324, 266),
):
    rows = tuple(y + i*69 for i in range(7))
    PHOTOS[model] = Photo((34, 120, 366, 184),
                          (Bank(rows, (first, first, first+31, first, first, first, first),
                                (last,)*7, 37,
                                {r: (first, first+79, first+161, last) for r in range(3, 7)}),))

for model, first, last, rows, display, card in (
    ('35', 75, 323, (206, 271, 335, 398, 463, 526, 590, 654), (50, 42, 349, 84),
     ()),
    ('45', 82, 323, (201, 265, 328, 390, 452, 515, 577, 639), (53, 42, 353, 86), ()),
    ('55', 78, 325, (205, 270, 335, 399, 463, 527, 591, 654), (49, 42, 352, 84),
     ()),
    ('65', 79, 322, (224, 288, 352, 415, 479, 542, 605, 668), (52, 42, 351, 83),
     (45, 149.5, 360.25, 202)),
    ('67', 78, 324, (225, 289, 352, 417, 481, 545, 608, 671), (52, 50, 353, 89),
     (41, 149, 358, 203)),
    ('70', 79, 324, (203, 267, 331, 396, 459, 523, 586, 649), (47, 42, 356, 86),
     ()),
    ('80', 79, 325, (204, 268, 332, 396, 459, 523, 586, 650), (49, 42, 355, 86),
     ()),
):
    bank = Bank(rows, (first, first, first, first+30, first-2, first-2, first-2, first-2),
                (last,)*8, 30 if not card else 34,
                {r: (first-3, first+70, first+157, last-3) for r in range(4, 8)},
                width_scale=0.92 if card else 1.0, first_width=(4, 30))
    PHOTOS[model] = Photo(display, (bank,), card=card)

for model, dx, dy, display in (
    ('41c', 0, 0, (34, 43, 365, 99)),
    ('41cv', 0, -3, (33, 43, 365, 96)),
    ('41cx', 1, -5, (42, 40, 360, 90)),
):
    rows = tuple(y+dy for y in (132, 224, 286, 350, 414, 477, 541, 604, 667))
    first = tuple(x+dx for x in (61, 73, 73, 74, 106, 75, 75, 75, 75))
    last = tuple(x+dx for x in (338, 326, 326, 326, 326, 324, 324, 324, 324))
    PHOTOS[model] = Photo(display, (Bank(rows, first, last, 39,
                                       {r: (75+dx, 156+dx, 240+dx, 324+dx) for r in range(5, 9)},
                                       row_heights={0: 24}, first_width=(5, 44)),),
                          lcd=True)

for model, left, right, display, paper, feed, card in (
    ('91', (78, 231, (353, 395, 438, 480), 24),
     (320, 524, (267, 310, 352, 395, 438, 480)),
     (62, 186, 356, 221),
     (378, 10, 530, 151), (560, 151, 590, 189), ()),
    ('92', (76, 230, (342, 385, 427, 470), 23),
     (320, 524, (258, 299, 342, 385, 428, 471)),
     (62, 177, 356, 215),
     (383, 7, 532, 151), (561, 147, 590, 183), ()),
    ('95c', (76, 230, (355, 399, 442, 486), 24),
     (319, 525, (267, 311, 355, 399, 442, 485)),
     (48, 183, 355, 219),
     (379, 8, 532, 188), (559, 150, 591, 190), ()),
    ('97', (75, 248, (339, 373, 407, 441, 474), 19),
     (320, 524, (258, 300, 343, 385, 427, 470)),
     (111, 176, 356, 216),
     (380, 8, 537, 128), (562, 145, 590, 182),
     (56, 295, 240, 321)),
):
    x1, x2, y, height = left
    left_bank = Bank(y, (x1,)*len(y), (x2,)*len(y), height, width_scale=0.96)
    x1, x2, y = right
    right_bank = Bank(y, (x1, x1+25, x1, x1, x1, x1+25),
                      (x2-25, x2, x2, x2, x2, x2-51), 24)
    PHOTOS[model] = Photo(display, (left_bank, right_bank), paper, feed, card, width=600)


# The HP-65 holder exposes one printed card ID digit farther to the right.
# Insets from the edges of the measured holder, clockwise from top left.
CARD_INSETS = {'65': (3, 3, 0, 0), '67': (3, 3, 0, 0)}

# Printed legend rectangles in photograph coordinates, in physical order.
# A box may include both lines of a stacked legend for the same detent.
SWITCH_LEGENDS = {
    '10': {1: ((74, 322, 101, 333), (145, 322, 166, 333)),
           2: ((232, 322, 256, 333), (273, 335, 293, 345), (313, 322, 337, 333))},
    '19c': {0: ((62, 321, 90, 333), (99, 336, 133, 346), (143, 321, 170, 333)),
            2: ((225, 321, 255, 333), (265, 336, 302, 346), (310, 321, 346, 333))},
    '21': {1: ((212, 132, 244, 146), (308, 132, 342, 146))},
    '22': {1: ((201, 133, 244, 145), (308, 133, 338, 145))},
    '25': {1: ((207, 132, 248, 146), (309, 132, 342, 146))},
    '25c': {1: ((207, 132, 248, 146), (309, 132, 342, 146))},
    '29c': {1: ((207, 132, 248, 146), (309, 132, 342, 146))},
    '33c': {1: ((211, 204, 242, 215), (296, 204, 318, 215))},
    '33e': {1: ((211, 205, 242, 216), (296, 205, 319, 216))},
    '34c': {1: ((218, 204, 248, 215), (298, 204, 319, 215))},
    '37e': {1: ((211, 205, 245, 216), (296, 205, 321, 216))},
    '38c': {1: ((211, 198, 245, 218), (296, 198, 325, 218))},
    '38e': {1: ((214, 200, 245, 221), (297, 200, 324, 221))},
    '55': {1: ((194, 144, 232, 158), (249, 130, 287, 143), (305, 144, 332, 158))},
    '65': {1: ((209, 120, 263, 135), (315, 120, 342, 135))},
    '67': {1: ((207, 118, 263, 136), (315, 118, 343, 136))},
    '91': {0: ((60, 267, 77, 276), (113, 267, 131, 276)),
           1: ((156, 266, 178, 277), (193, 255, 213, 265), (223, 266, 252, 277)),
           2: ((159, 292, 181, 302), (194, 302, 214, 312), (227, 292, 250, 302))},
    '92': {0: ((60, 258, 80, 267), (113, 258, 131, 267)),
           1: ((155, 257, 179, 267), (195, 246, 213, 255), (227, 257, 252, 267)),
           2: ((157, 277, 187, 298), (221, 277, 248, 298)),
           3: ((59, 281, 79, 292), (113, 281, 134, 292))},
    '95c': {0: ((61, 267, 79, 277), (114, 267, 131, 277)),
            1: ((154, 267, 179, 277), (187, 256, 217, 266), (224, 267, 252, 277)),
            2: ((159, 293, 186, 303), (222, 293, 243, 303))},
    '97': {0: ((70, 255, 88, 266), (124, 255, 143, 266)),
           1: ((167, 255, 188, 266), (200, 245, 230, 254), (233, 255, 258, 265)),
           2: ((168, 277, 198, 288), (232, 277, 253, 288))},
}

for models, off, on in (
    (('21', '22', '25', '25c', '27', '29c'), (56, 132, 89, 146), (153, 132, 178, 146)),
    (('31e', '32e', '33c', '33e', '34c', '37e', '38c', '38e'),
     (73, 200, 103, 219), (153, 201, 172, 219)),
    (('35', '70', '80'), (56, 145, 86, 160), (139, 145, 166, 160)),
    (('45',), (63, 144, 92, 157), (145, 144, 168, 157)),
    (('55',), (67, 145, 95, 157), (146, 145, 170, 157)),
    (('65', '67'), (59, 119, 86, 135), (140, 119, 161, 135)),
):
    for model in models:
        SWITCH_LEGENDS.setdefault(model, {})[0] = (off, on)


# Every HP-95C measurement above uses the 3123 x 2783 frame of the HP-95C
# photograph. The face itself is Eric Rechlin's corrected face at its packaged
# size (upstream/photos/HP 95C.png, tools/photo_faceplates.py).
