"""slots.py: garrison barricade slot layout - the Python twin of Garrison_Slot_Layout in building.cpp.

A type's facade is a list of wall-base segments (face, x0, y0, len), pixels relative to the
building's draw point; (x0,y0) is the LEFT end of the segment and len its horizontal extent.
  face 0 = left/south-west wall, runs "\\" : y = y0 + t/2
  face 1 = right/south-east wall, runs "/" : y = y0 - t/2
  face 2 = frontal wall (art drawn face-on), runs flat : y = y0
AUTO holds the V found by vfit.py (bottom corner bx,by + left/right lengths); SEGMENTS overrides
it for types whose walls are not one V. Types in neither table use the foundation's own edges.
"""

PITCH = 15        # minimum slot spacing (px along x)
MARGIN = 6        # clearance from each end of a segment

AUTO = {
    'ABAN01': (-96, 81, 28, 121),
    'ABAN02': (62, 86, 64, 46),
    'ABAN03': (-59, 66, 60, 85),
    'ABAN04': (52, 61, 80, 20),
    'ABAN05': (22, 55, 25, 38),
    'ABAN06': (1, 41, 20, 35),
    'ABAN07': (0, 43, 40, 37),
    'ABAN08': (0, 43, 44, 43),
    'ABAN09': (2, 32, 42, 15),
    'ABAN10': (2, 35, 31, 34),
    'ABAN11': (0, 37, 30, 22),
    'ABAN12': (-6, 35, 30, 30),
    'ABAN13': (5, 15, 15, 12),
    'ABAN14': (3, 21, 21, 16),
    'ABAN15': (3, 17, 20, 14),
    'CA0001': (-8, 54, 34, 16),
    'CA0002': (0, 66, 27, 24),
    'CA0003': (-10, 40, 26, 16),
    'CA0004': (-21, 33, 25, 36),
    'CA0005': (-25, 31, 21, 42),
    'CA0006': (-26, 31, 20, 43),
    'CA0010': (-1, 42, 45, 14),
    'CA0015': (0, 19, 22, 21),
    'CA0016': (0, 19, 22, 21),
    'CITY01': (36, 50, 68, 31),
    'CITY02': (-30, 54, 27, 54),
    'CITY03': (29, 55, 69, 30),
    'CITY04': (18, 53, 46, 15),
    'CITY05': (27, 52, 65, 13),
    'CITY06': (64, 61, 87, 21),
    'CITY07': (34, 59, 78, 27),
    'CITY08': (5, 38, 10, 29),
    'CITY09': (2, 44, 40, 41),
    'CITY10': (0, 46, 48, 47),
    'CITY11': (1, 45, 32, 9),
    'CITY12': (1, 38, 33, 10),
    'CITY13': (5, 36, 39, 9),
    'CITY14': (0, 22, 22, 21),
    'CITY15': (51, 69, 96, 41),
    'CITY16': (48, 57, 82, 27),
    'CITY17': (-20, 60, 49, 88),
    'CITY18': (-23, 78, 18, 79),
    'CITY22': (0, 43, 38, 40),
}

SEGMENTS = {
    # low block (left wall) + the tower, whose art is drawn face-on
    'CITY17': [(0, -69, 35, 49), (2, -15, 59, 77)],
    # L-shaped block: west wing (both walls) + the long east wing
    'CITY18': [(0, -99, 64, 36), (1, -63, 82, 27), (1, -23, 77, 79)],
    # face-on blocks (striped + white) and the right-hand block's south-east wall
    'CITY06': [(2, -2, 53, 64), (1, 64, 62, 21)],
    # a single face-on block
    'CITY08': [(2, -25, 36, 49)],
    # hexagonal pod: the bottom edge has a flat face-on middle (the crate below it is not a wall)
    'CA0003': [(0, -40, 25, 24), (2, -16, 33, 32), (1, 16, 33, 22)],
    # crashed hull: its lower edge, not the debris on the ground
    'CA0001': [(0, -48, 35, 40), (1, -8, 54, 44)],
}


def v_segments(bx, by, l, r):
    segs = []
    if l > 0:
        segs.append((0, bx - l, by - l // 2, l))
    if r > 0:
        segs.append((1, bx, by, r))
    return segs


def type_segments(name, fw, fh):
    if name in SEGMENTS:
        return SEGMENTS[name]
    if name in AUTO:
        return v_segments(*AUTO[name])
    # fallback: the foundation's two front edges, pulled in a little
    return v_segments((fw - fh) * 24, (fw + fh) * 12 - 6, fh * 24 - 12, fw * 24 - 12)


def seg_point(seg, t):
    face, x0, y0, ln = seg
    if face == 0:
        return x0 + t, y0 + t // 2
    if face == 1:
        return x0 + t, y0 - t // 2
    return x0 + t, y0


def layout(name, fw, fh, maxocc):
    """Slots in manning order: list of (face, x, y)."""
    segs = type_segments(name, fw, fh)
    caps = []
    for s in segs:
        usable = s[3] - 2 * MARGIN
        caps.append(usable // PITCH + 1 if usable >= 0 else (1 if s[3] >= 8 else 0))
    total = sum(caps)
    n = min(maxocc, total)
    share = [0] * len(segs)
    # deal the slots out one at a time to the segment with the most capacity left per slot dealt
    for _ in range(n):
        i = max((i for i in range(len(segs)) if share[i] < caps[i]), key=lambda i: (caps[i] / (share[i] + 1), -i))
        share[i] += 1
    pts = []
    for s, m in zip(segs, share):
        usable = s[3] - 2 * MARGIN
        for j in range(m):
            if usable < 0:
                t = s[3] // 2
            elif m == 1:
                t = MARGIN + usable // 2
            else:
                t = MARGIN + usable * j // (m - 1)
            x, y = seg_point(s, t)
            pts.append((s[0], x, y))
    # manning order: the front-most slot first, then always the slot farthest from those taken
    order = []
    left = list(range(len(pts)))
    if left:
        first = max(left, key=lambda i: (pts[i][2], -i))
        order.append(first)
        left.remove(first)
    while left:
        def gap(i):
            return min((pts[i][1] - pts[j][1]) ** 2 + (pts[i][2] - pts[j][2]) ** 2 for j in order)
        nxt = max(left, key=lambda i: (gap(i), -i))
        order.append(nxt)
        left.remove(nxt)
    return [pts[i] for i in order]
