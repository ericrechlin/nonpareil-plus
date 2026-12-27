#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compact mode for the default faces.

    /usr/bin/python3 tools/face_compact.py FACE ...

Every default face has at its end what add() appends: the "compact X Y W H" rectangle, the part of the face that does
something. The rectangle holds the display and the bezel around it, the
annunciators, every key with the legends printed around it, the switches and
their labels, and on a printing calculator the paper and its buttons. Each
edge then closes in to the innermost panel around them: it cuts just inside
the last boundary of a panel, frame, rail, border or change of plane that
lies between the edge and the kept items, so none of those shows
(the darker plane above a landscape Voyager's display, a portrait Voyager's
silver rails, the 25's beige border and wordmark strip). Lettering and other
small artwork is never cut through, and a wordmark or a script beyond the
keys is left out. Every legend stays, tagged or not; a portrait Woodstock
keeps room under its keys for a Panamatik board's name; a Topcat keeps only
the lower half of its paper, by the print line; and the margin is the same
left and right of the kept items. The apps' Compact mode (View > Compact Mode on Windows,
View > Preferences on Android, the checkbox after the skin menu on the Web)
shows that rectangle in place of the whole face.

Run on its own, it prints the rectangle for each FACE and changes nothing.
"""
import argparse
import math
import pathlib
import shlex
import sys

MARK = '# Compact mode (tools/face_compact.py)'
# Tags whose drawing is lettering (never cut, never a panel).
LETTERING = ('legend', 'key-legend', 'key-front', 'wordmark')
# The faces whose paper Compact halves (about half the printable area off the top).
TOPCATS = ('91', '92', '95c', '97')
# The calculators a Panamatik Low Power board runs in (native/panamatik.c), and the
# room its name takes under the keys: the label's gap to the nameplate (LABEL_GAP).
PANAMATIK_HOSTS = ('21', '22', '25', '25c', '27', '29c', '31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')
LABEL_GAP = 0.04


def tokens(line):
    """A face line's words. Only a line that starts with # is a comment: a
    colour (#rrggbb) inside a line is a word."""
    return [] if line.lstrip().startswith('#') else shlex.split(line)


def boxes(lines, model=None):
    """The face's size and the boxes Compact keeps, in design pixels. Every
    text beside a key is a legend and kept, whatever its tag (the HP-67's
    legends under its bottom row are untagged), but for letter-spaced
    lettering (a Spice's nameplate). On a Topcat only the lower
    half of the paper is kept: the half by the print line."""
    size = None
    keep = []
    keys = []
    texts = []
    display = None
    rects = []
    tag = 'none'
    for line in lines:
        try:
            t = tokens(line)
        except ValueError:
            continue
        if not t:
            continue
        k = t[0]
        num = []
        for word in t[1:]:
            try:
                num.append(float(word))
            except ValueError:
                break
        if k == 'size':
            size = num[:2]
        elif k == 'tag':
            tag = t[1]
        elif k == 'display':
            display = num[:4]
            keep.append(display)
        elif k == 'key' and len(num) >= 5:
            keep.append(num[1:5])
            keys.append(num[1:5])
        elif k in ('switch', 'annunciator') and len(num) >= 5:
            keep.append(num[1:5])
        elif k == 'switchlabel' and len(num) >= 6:
            keep.append(num[2:6])
        elif k == 'paper' and len(num) >= 4 and model in TOPCATS:
            x, y, w, h = num[:4]
            keep.append([x, y + h / 2, w, h / 2])
        elif k in ('paper', 'paperbutton') and len(num) >= 4:
            keep.append(num[:4])
        elif k == 'rect' and len(num) >= 4:
            rects.append(num[:4])
        elif k == 'text' and tag not in ('wordmark', 'frame') and len(num) >= 3:
            x, y, s = num[:3]
            words = [w for w in t[4:] if w in ('left', 'right', 'center')]
            label = t[-1]
            w = 0.62 * s * max(1, len(label))
            align = words[0] if words else 'left'
            x0 = x - w / 2 if align == 'center' else x - w if align == 'right' else x
            texts.append(([x0, y - 0.6 * s, w, 1.2 * s], tag in ('legend', 'key-legend'), y, label, s))
    # Letter-spaced lettering (a line with eight or more one-letter texts: a Spice's nameplate,
    # its model number too) is no legend.
    def spaced(y, s):
        return sum(1 for _, _, y2, l2, _ in texts if abs(y2 - y) < 0.25 * s and len(l2) == 1) >= 8
    for box, legend, y, label, s in texts:   # a legend: tagged, or above or below a key and across it
        if not legend and spaced(y, s):
            continue
        x0, y0, w, h = box
        if legend or any(x0 < kx + kw and x0 + w > kx and y0 < ky + kh + 0.75 * kh and y0 + h > ky - 0.75 * kh
                         for kx, ky, kw, kh in keys):
            keep.append(box)
    # The bezel: the largest rectangle drawn around the display that is
    # still a frame of the glass and not a whole panel.
    if display:
        dx, dy, dw, dh = display
        around = [r for r in rects if r[0] <= dx and r[1] <= dy and r[0] + r[2] >= dx + dw and
                  r[1] + r[3] >= dy + dh and r[2] * r[3] < 2.2 * dw * dh]
        if around:
            keep.append(max(around, key=lambda r: r[2] * r[3]))
    return size, keep


def guise_room(lines, model):
    """On a calculator a Panamatik board can run, the band where the board's
    name is printed when the face is dressed (np_face_apply_guise): under the
    keys, down to the nameplate (the first frame below them) less the
    label's gap, when there is room there (a portrait Woodstock). None
    elsewhere: a landscape face prints it beside the display, a Spice face
    under its switches, both inside the crop already."""
    if model not in PANAMATIK_HOSTS:
        return None
    keys = []
    for line in lines:   # each key's cover where it has one, as np_face_apply_guise measures
        t = line.split()
        if t and t[0] == 'key' and len(t) >= 6:
            at = t.index('cover') + 1 if 'cover' in t else 2
            try:
                keys.append(tuple(float(v) for v in t[at:at + 4]))
            except ValueError:
                pass
    if not keys:
        return None
    bottom = max(y + h for x, y, w, h in keys)
    left, right = min(x for x, y, w, h in keys), max(x + w for x, y, w, h in keys)
    size = next((float(t.split()[2]) for t in lines if t.startswith('size ')), None)
    plates = [it[1] for it in artwork(lines) if it[5] == 'frame' and it[1] >= bottom - 1]
    if not plates or not size:
        return None
    plate = min(plates)
    room = plate - bottom
    if room < 0.03 * size:
        return None
    return [left, bottom, right - left, room - LABEL_GAP * room]


def gap(lines):
    """The horizontal gap between neighbouring keys of a row."""
    keys = []
    for line in lines:
        t = line.split()
        if t and t[0] == 'key' and len(t) >= 6:
            try:
                keys.append(tuple(float(v) for v in t[2:6]))
            except ValueError:
                pass
    gaps = []
    for x, y, w, h in keys:
        right = [k[0] - (x + w) for k in keys if abs(k[1] - y) < 1 and k[0] > x]
        if right:
            gaps.append(min(right))
    gaps = sorted(g for g in gaps if g > 0)
    return gaps[len(gaps) // 2] if gaps else 8


def glyphs(moves, w, h, face):
    """Whether an untagged path is lettering: outlined glyphs (five or more
    contours) in a band under a tenth of the face's shorter side, such as
    a traced script ("Continuous Memory")."""
    return moves >= 5 and min(w, h) < 0.1 * min(face)


def artwork(lines):
    """Bounding boxes of the drawn items (rects, ellipses, lines, paths and
    text): [x0, y0, x1, y1, kind, tag]."""
    items = []
    path = None
    tag = 'none'
    face = [0.0, 0.0]
    def done(box):
        if box[4] == 'path' and glyphs(box[5], box[2] - box[0], box[3] - box[1], face):
            box[4] = 'mark'
        items.append(box[:5] + [box[6]])
    for line in lines:
        try:
            t = tokens(line)
        except ValueError:
            continue
        if not t:
            continue
        k = t[0]
        if k != 'path+' and path:
            done(path)
            path = None
        if k == 'size' and len(t) > 2:
            try:
                face = [float(t[1]), float(t[2])]
            except ValueError:
                pass
        if k == 'tag' and len(t) > 1:
            tag = t[1]
        lettering = tag in LETTERING
        ink = 'mark' if tag == 'wordmark' else 'text'
        nums = []
        for word in t[1:]:
            try:
                nums.append(float(word))
            except ValueError:
                nums.append(None)
        if k in ('rect', 'ellipse') and len(nums) >= 4 and None not in nums[:4]:
            x, y, w, h = nums[:4]
            pad = 1.0
            if 'stroke' in t:
                i = t.index('stroke')
                try:
                    pad += float(t[i + 2]) / 2
                except (IndexError, ValueError):
                    pass
            items.append([x - pad, y - pad, x + w + pad, y + h + pad, ink if lettering else k, tag])
        elif k == 'line' and len(nums) >= 5 and None not in nums[:5]:
            x1, y1, x2, y2, width = nums[:5]
            pad = width / 2 + 1
            items.append([min(x1, x2) - pad, min(y1, y2) - pad, max(x1, x2) + pad, max(y1, y2) + pad,
                          ink if lettering else k, tag])
        elif k == 'text' and len(nums) >= 3 and None not in nums[:3]:
            x, y, size = nums[:3]
            words = [w for w in t[4:] if w in ('left', 'right', 'center')]
            w = 0.62 * size * max(1, len(t[-1]))
            align = words[0] if words else 'left'
            x0 = x - w / 2 if align == 'center' else x - w if align == 'right' else x
            items.append([x0, y - 0.6 * size, x0 + w, y + 0.6 * size, 'text', tag])
        elif k in ('path', 'path+'):
            values = []
            started = False
            for word in t[1:]:
                if word in 'MLCQZ' and len(word) == 1:
                    started = True
                    continue
                if started:
                    try:
                        values.append(float(word))
                    except ValueError:
                        pass
            xs, ys = values[0::2], values[1::2]
            if xs and ys:
                box = [min(xs) - 1, min(ys) - 1, max(xs) + 1, max(ys) + 1, ink if lettering else 'path',
                       t.count('M'), tag]
                if k == 'path+' and path:
                    path = [min(path[0], box[0]), min(path[1], box[1]), max(path[2], box[2]), max(path[3], box[3]),
                            path[4], path[5] + box[5], path[6]]
                else:
                    if path:
                        done(path)
                    path = box
    if path:
        done(path)
    return items


def outline(t):
    """A path's contours, its curves flattened to points; the words after
    the path's options."""
    contours, point, cmd, nums, skip = [], None, None, [], 0
    def finish(cmd, nums):
        nonlocal point
        if cmd == 'M' and len(nums) == 2:
            point = (nums[0], nums[1])
            contours.append([point])
        elif cmd == 'L' and len(nums) == 2 and contours:
            point = (nums[0], nums[1])
            contours[-1].append(point)
        elif cmd in ('Q', 'C') and contours and point and len(nums) == (4 if cmd == 'Q' else 6):
            ctrl = [point] + [(nums[i], nums[i + 1]) for i in range(0, len(nums), 2)]
            for step in range(1, 9):
                u = step / 8
                pts = ctrl
                while len(pts) > 1:      # de Casteljau
                    pts = [((1 - u) * a[0] + u * b[0], (1 - u) * a[1] + u * b[1]) for a, b in zip(pts, pts[1:])]
                contours[-1].append(pts[0])
            point = (nums[-2], nums[-1])
    for word in t:
        if skip:
            skip -= 1
            continue
        if word == 'anchor':
            skip = 2
            continue
        if word in ('M', 'L', 'Q', 'C', 'Z'):
            cmd, nums = word, []
            continue
        if cmd and cmd != 'Z':
            try:
                nums.append(float(word))
            except ValueError:
                continue
            if len(nums) == {'M': 2, 'L': 2, 'Q': 4, 'C': 6}[cmd]:
                finish(cmd, nums)
                if cmd == 'M':
                    cmd = 'L'            # coordinates after a move are lines
                nums = []
    return [c for c in contours if len(c) > 1]


def surfaces(lines, size):
    """Where an edge may cut just inside a panel: for each axis, the positions
    a low edge (left, top) moves in to and those a high edge (right, bottom)
    moves in to. They come from the surfaces that span at least 30% of the
    face across that axis: a rect's sides (past its outline), a line, a long
    straight side of a path (the inside of a frame drawn as one path), and a
    path's sides where they curve (a Classic's flared keyboard ring): the
    position inside the path on every row but its ends."""
    cuts = [[[], []], [[], []]]   # cuts[axis][side]
    def add(axis, low, high, span):
        if span >= 0.3 * size[1 - axis]:
            cuts[axis][0].append(low)
            cuts[axis][1].append(high)
    paths, tag = [], 'none'
    for line in lines:
        try:
            t = tokens(line)
        except ValueError:
            continue
        if not t:
            continue
        k = t[0]
        if k == 'tag' and len(t) > 1:
            tag = t[1]
        if k == 'path+' and paths and paths[-1] is not None:
            paths[-1] += t[1:]
            continue
        if k == 'path':
            paths.append(None if tag in LETTERING else t[1:])
            continue
        if tag in LETTERING:
            continue
        if k == 'rect':
            try:
                x, y, w, h = (float(v) for v in t[1:5])
            except ValueError:
                continue
            half = 0.0
            if 'stroke' in t:
                try:
                    half = float(t[t.index('stroke') + 2]) / 2
                except (IndexError, ValueError):
                    pass
            for axis, a, length, span in ((0, x, w, h), (1, y, h, w)):
                add(axis, a + half, a + half, span)                     # its near side, past the outline
                add(axis, a + length + half, a + length - half, span)   # its far side
        elif k == 'line':
            try:
                x1, y1, x2, y2, width = (float(v) for v in t[1:6])
            except ValueError:
                continue
            if abs(x1 - x2) < 0.5:
                add(0, x1 + width / 2, x1 - width / 2, abs(y2 - y1))
            if abs(y1 - y2) < 0.5:
                add(1, y1 + width / 2, y1 - width / 2, abs(x2 - x1))
    for words in paths:
        if not words:
            continue
        contours = outline(words)
        if contours:
            xs = [p[0] for c in contours for p in c]
            ys = [p[1] for c in contours for p in c]
            if glyphs(words.count('M'), max(xs) - min(xs), max(ys) - min(ys), size):
                continue
        for c in contours:                       # straight sides
            for (x1, y1), (x2, y2) in zip(c, c[1:]):
                if abs(x1 - x2) < 0.5:
                    add(0, x1, x1, abs(y2 - y1))
                if abs(y1 - y2) < 0.5:
                    add(1, y1, y1, abs(x2 - x1))
        edges = [(p, q) for c in contours for p, q in zip(c, c[1:] + c[:1])]
        if not edges:
            continue
        for axis in (0, 1):                      # sides that curve: inside on every row
            across = 1 - axis
            lo_a = min(min(p[across], q[across]) for p, q in edges)
            hi_a = max(max(p[across], q[across]) for p, q in edges)
            if hi_a - lo_a < 0.3 * size[across]:
                continue
            low, high = [], []
            for step in range(1, 40):
                v = lo_a + (hi_a - lo_a) * (0.05 + 0.9 * step / 40)
                hits = [p[axis] + (q[axis] - p[axis]) * (v - p[across]) / (q[across] - p[across])
                        for p, q in edges if (p[across] - v) * (q[across] - v) < 0 and q[across] != p[across]]
                if hits:
                    low.append(min(hits))
                    high.append(max(hits))
            if low:
                add(axis, max(low), min(high), hi_a - lo_a)
    return cuts


def snap(crop, inner, cuts, least):
    """Each edge moves in to the innermost panel boundary between it and the
    kept boxes, staying `least` outside them (a panel's edge may sit as close
    to a bezel or a key as it does on the calculator)."""
    for axis in (0, 1):
        lo = [c for c in cuts[axis][0] if crop[axis] + 0.5 < c <= inner[axis] - least]
        hi = [c for c in cuts[axis][1] if inner[axis + 2] + least <= c < crop[axis + 2] - 0.5]
        if lo:
            crop[axis] = max(lo)
        if hi:
            crop[axis + 2] = min(hi)
    return crop


def tidy(crop, inner, items, size, m, cuts):
    """Move each crop edge so that it cuts no lettering or small artwork into
    a sliver: an item that crosses an edge is left out, or taken whole when
    it is small (2.5 key gaps at most; a bigger one is cut through, as a
    Topcat's paper window) and the edge cannot move inward past it (with a margin that
    stops at the nearest panel boundary, so a rail does not come back); a
    small item lying by an edge outside the kept boxes is cropped off. A
    mark (a wordmark, a script) is never taken whole: it is cropped off
    wherever it lies between an edge and the kept boxes.
    Surfaces (shapes spanning 30% of the face across the edge's axis or
    along it) are cut cleanly and are snap()'s. An edge stays at least
    `least` outside the kept boxes and inside the face."""
    least = 0.35 * m
    for _ in range(12):
        moved = False
        for axis in (0, 1):
            limit_in = (inner[axis] - least, inner[axis + 2] + least)   # an edge may not pass these
            face = size[axis]
            for side in (0, 1):            # 0: the low edge, 1: the high edge
                e = crop[axis + 2 * side]
                for it in items:
                    a, b = it[axis], it[axis + 2]
                    if it[3 - axis] <= crop[1 - axis] or it[1 - axis] >= crop[3 - axis]:
                        continue           # beside the crop, not across this edge
                    across = it[3 - axis] - it[1 - axis]
                    if it[4] not in ('text', 'mark') and (b - a >= 0.3 * face or across >= 0.3 * size[1 - axis]):
                        continue           # a surface: a clean cut through it
                    mark = it[4] == 'mark'
                    inside = (b - e) if side == 0 else (e - a)
                    outside = (e - a) if side == 0 else (b - e)
                    if inside <= 0:
                        continue
                    if outside > 0:             # it crosses the edge: leave it out, or
                        out = b if side == 0 else a     # take it whole if the edge cannot move in
                        fits = out <= limit_in[0] if side == 0 else out >= limit_in[1]
                        if fits or mark:
                            want = out
                        elif b - a > 2.5 * m:
                            continue                    # too big to take whole: a clean cut (a paper window)
                        elif side == 0:
                            want = a - least
                            want = max([want] + [c for c in cuts[axis][0] if want < c <= a])
                        else:
                            want = b + least
                            want = min([want] + [c for c in cuts[axis][1] if b <= c < want])
                    elif (inside < m or mark) and (a >= e if side == 0 else b <= e) and \
                            (b <= inner[axis] if side == 0 else a >= inner[axis + 2]):
                        want = b if side == 0 else a         # a thin thing by the edge: out,
                        if want > limit_in[0] if side == 0 else want < limit_in[1]:
                            continue                         # or kept where that would crowd the keys
                    else:
                        continue
                    if mark and (want <= inner[axis] - 1 if side == 0 else want >= inner[axis + 2] + 1):
                        pass                   # a mark goes even where the edge comes close to the keys
                    elif side == 0 and want > limit_in[0]:
                        want = min(a, e) - least if a < limit_in[0] else limit_in[0]
                    elif side == 1 and want < limit_in[1]:
                        want = max(b, e) + least if b > limit_in[1] else limit_in[1]
                    want = max(0.0, min(face, want))
                    if abs(want - e) > 0.5:
                        e = want
                        moved = True
                crop[axis + 2 * side] = e
        if not moved:
            break
    return crop


def symmetric(crop, inner, size, m):
    """The same margin left and right of the kept boxes (the 25
    landscape and 65 portrait a little looser on the right, the Spice
    portrait tighter): the looser of the two, unless it is over half a key
    gap, which is a rail or ring left in, and then the tighter."""
    left, right = inner[0] - crop[0], crop[2] - inner[2]
    if abs(left - right) > 1:
        side = max(left, right) if max(left, right) <= 0.5 * m else min(left, right)
        crop[0], crop[2] = max(0.0, inner[0] - side), min(size[0], inner[2] + side)
    return crop


SPICE = ('31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')


def nameplate_bar(lines, crop, inner, size):
    """A Spice: the crop ends above the nameplate at the foot of the face, so no hint of it shows
    (a rect below the kept boxes whose top lies inside the crop)."""
    tops = [float(t[2]) for t in map(tokens, lines)
            if len(t) > 5 and t[0] == 'rect' and float(t[3]) > 0.05 * size[0]
            and inner[3] < float(t[2]) < crop[3]]
    if tops:
        crop[3] = float(math.floor(min(tops)))
    return crop


# The HP-19C in portrait: the view ends this far under the bottom row of keys (its Continuous Memory
# script, which would show only in part, is left out).
ROOM_19C = 16
WOODSTOCKS = ('21', '22', '25', '25c', '27', '29c')
PANEL_EDGE = 46                  # a landscape Woodstock: clear of the panel's side and its corner
PANEL_SIDE, PANEL_FOOT = 50, 1193    # portrait: clear of the panel's sides and lower edge


def landscape_margins(lines, crop, inner, size):
    """A Woodstock in landscape: half a key gap left and right of the kept boxes and under the
    keys, inside the panel, whose edge is 34 from the face's sides and rounded at its foot."""
    keys = [tokens(line) for line in lines if line.startswith('key ')]
    foot = max(float(t[3]) + float(t[5]) for t in keys)
    m = 0.5 * gap(lines)
    crop[0] = float(max(PANEL_EDGE, math.ceil(inner[0] - m)))
    crop[2] = float(min(size[0] - PANEL_EDGE, math.floor(inner[2] + m)))
    crop[3] = float(math.floor(foot + m))     # the Panamatik name is beside the display here
    return crop


def panel_view(lines, crop, inner, size):
    """A Woodstock in portrait: the view stays inside the case, with no rounded corner of it and
    nothing of the panel's lower edge or the nameplate. A third of a key gap surrounds the
    display and the keys, with more under them for a Panamatik board's name and the Continuous
    Memory script, as far as PANEL_FOOT."""
    m = 0.35 * gap(lines)
    foot = max(float(t[3]) + float(t[5]) for t in map(tokens, lines) if t and t[0] == 'key')
    script = [b[3] + 2 for b in artwork(lines)      # not the nameplate's lettering (tag frame)
              if b[4] == 'mark' and b[5] != 'frame' and foot - m < b[1] and b[3] < PANEL_FOOT + 2]
    crop[0] = float(max(PANEL_SIDE, math.ceil(inner[0] - m)))
    crop[1] = float(math.ceil(inner[1] - m))
    crop[2] = float(min(size[0] - PANEL_SIDE, math.floor(inner[2] + m)))
    crop[3] = float(min(PANEL_FOOT, math.ceil(max([inner[3], inner[3] + m] + script))))
    return crop


CLASSICS = ('35', '45', '55', '65', '67', '70', '80')


def key_columns(lines, crop, inner, size, m, items, cuts):
    """A Classic in landscape: the same margin left and right of the outermost key columns, the
    tighter of the two where the kept boxes and the artwork still fit, else the looser."""
    keys = [tokens(line) for line in lines if line.startswith('key ')]
    left = min(float(t[2]) for t in keys)
    right = max(float(t[2]) + float(t[4]) for t in keys)
    near, far = sorted((left - crop[0], crop[2] - right))
    for margin in (near, far):
        wide = [left - margin, crop[1], right + margin, crop[3]]
        if wide[0] < 0 or wide[2] > size[0]:
            continue
        if wide[0] > inner[0] + 0.01 or wide[2] < inner[2] - 0.01:
            continue                                   # it would cut a kept box
        if margin == far or tidy(list(wide), inner, items, size, m, cuts) == wide:
            return wide
    return crop


def bezel_top(lines, crop):
    """The HP-75C: the crop starts at the top edge of the display's recessed frame, so the
    glass shows with the shadow along its top (the recess is the first dark rect that holds
    the display from above)."""
    display = next(t for t in map(tokens, lines) if t and t[0] == 'display')
    x, y = float(display[1]), float(display[2])
    around = sorted((float(t[3]) * float(t[4]), float(t[2])) for t in map(tokens, lines)
                    if len(t) > 5 and t[0] == 'rect' and float(t[1]) < x < float(t[1]) + float(t[3])
                    and float(t[2]) < y < float(t[2]) + float(t[4]))
    if len(around) > 1:                  # the smallest is the glass, the next its frame
        crop[1] = min(crop[1], around[1][1])
    return crop


def card_window(lines, crop):
    """An HP-65 or HP-67: the whole card window stays in the view. The apps size the card from
    it, and from a fixed width instead when an edge of it is outside."""
    for t in map(tokens, lines):
        if t and t[0] == 'rect' and t[-2:] == ['fill', 'window']:
            x, w = float(t[1]), float(t[3])
            more = max(0, math.ceil(max(crop[0] - math.floor(x), math.ceil(x + w) - crop[2])))
            crop[0], crop[2] = crop[0] - more, crop[2] + more     # the margins stay equal
    return crop


def inside_edges(lines, crop):
    """The HP-55 in landscape: the same margin beyond the outer key columns on both sides,
    narrow enough that the dark curves of the case's edges are outside the view (the face has
    its switches in to match)."""
    keys = [tokens(line) for line in lines if line.startswith('key ')]
    crop[0] = float(math.ceil(min(float(t[2]) for t in keys) - 35))
    crop[2] = float(math.floor(max(float(t[2]) + float(t[4]) for t in keys) + 35))
    return crop


def compact(lines, model=None):
    size, keep = boxes(lines, model)
    if not size or not keep:
        return None
    room = guise_room(lines, model)
    if room:
        keep.append(room)
    m = round(0.75 * gap(lines), 1)
    inner = [min(b[0] for b in keep), min(b[1] for b in keep),
             max(b[0] + b[2] for b in keep), max(b[1] + b[3] for b in keep)]
    crop = [max(0, inner[0] - m), max(0, inner[1] - m), min(size[0], inner[2] + m), min(size[1], inner[3] + m)]
    cuts = surfaces(lines, size)
    crop = snap(crop, inner, cuts, max(1.0, 0.1 * m))      # in to the innermost panel
    items = artwork(lines)
    crop = tidy(crop, inner, items, size, m, cuts)          # no lettering or sliver is cut
    crop = symmetric(crop, inner, size, m)                  # the same margin either side
    crop = tidy(crop, inner, items, size, m, cuts)
    if model == '75c':
        crop = bezel_top(lines, crop)
    if model == '19c' and size[0] < size[1]:                # portrait: room under the keys
        crop[3] = min(size[1], max(crop[3], inner[3] + ROOM_19C))
    if model in WOODSTOCKS:
        crop = (landscape_margins(lines, crop, inner, size) if size[0] > size[1]
                else panel_view(lines, crop, inner, size))
    if model in SPICE:
        crop = nameplate_bar(lines, crop, inner, size)
    if model in CLASSICS and size[0] > size[1]:            # in landscape
        crop = key_columns(lines, crop, inner, size, m, items, cuts)
    if model in ('65', '67'):
        crop = card_window(lines, crop)
    if model == '55' and size[0] > size[1]:
        crop = inside_edges(lines, crop)
    if model in ('10c', '11c', '12c', '15c', '16c') and size[0] < size[1]:
        # The LCD bezel extends farther left than the keys. Mirror the left
        # rail across the case to keep the outer key rims and bracket hooks.
        crop[2] = size[0] - crop[0]
    x0, y0 = math.ceil(crop[0] - 0.01), math.ceil(crop[1] - 0.01)
    x1, y1 = min(int(size[0]), math.floor(crop[2] + 0.01)), min(int(size[1]), math.floor(crop[3] + 0.01))
    return [f'compact {x0} {y0} {x1 - x0} {y1 - y0}']


def model(path):
    """The model a default face is for, from its folder: 25-adaptive."""
    name = path.parent.name
    return name.removesuffix('-adaptive') if name.endswith('-adaptive') else None


def add(path):
    """Append the compact rectangle to a written face (once)."""
    text = path.read_text(encoding='utf-8')
    lines = compact(text.splitlines(), model(path))
    if lines:                     # a group named hide-... is left out of Compact
        lines += [f'compact-hide {name}' for name in dict.fromkeys(
            t[1] for t in map(tokens, text.splitlines()) if len(t) == 2 and t[0] == 'compact-group'
            and t[1].startswith('hide-'))]
    if lines and MARK not in text:
        path.write_text(text.rstrip('\n') + '\n' + MARK + '\n' + '\n'.join(lines) + '\n', encoding='utf-8')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('faces', nargs='+', type=pathlib.Path)
    for path in ap.parse_args().faces:
        lines = compact(path.read_text(encoding='utf-8').splitlines(), model(path))
        print(f'{path}: {lines[0] if lines else "no compact"}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
