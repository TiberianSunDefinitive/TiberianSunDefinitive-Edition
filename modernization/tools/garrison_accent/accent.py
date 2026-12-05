"""accent.py: the garrison overlays of a held civilian structure as building.cpp draws them: the house colour on the
roof (band and fixtures) and on the window barricades, the flag pole, and the sandbag ring.

Python twin of Garrison_Roof_Shape, Garrison_Barricade_House_Shape, Garrison_Flag_Base and Garrison_Wall_Bags in
OpenTS-src/code/building.cpp, and the owner of their three tables.

    py -I accent.py proof [OUTDIR] [NAMES]     sheets: the art and the held look, normal and damaged, per theatre
    py -I accent.py emit                       the C++ tables GarrisonRingTable[], GarrisonFlagTable[], GarrisonRoofs[]
    py -I audit.py ...                         the measured checks and the overlay sheets (see audit.py)

Coordinates are pixels from the building's draw point, the centre of the art canvas. Every design is made on the art
of its own frame and theatre; a frame the tables do not list has no band.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, math, zlib, struct
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr'))
from compose import *          # art, THEATER, SAND, BAR, FLAG, flag_base, Canvas, sheet, label, remap_pal, garrisonables
import slots

REF = (_SUN_DEV.replace("/", "\\") + '\\modernization\\docs\\_triage\\intake-2026-11-19\\ra2_garrison_team_colour_reference.png')

# ---------------------------------------------------------------- roof design
# name: {frame: [part, ...]}; frame 0 = normal art, 1 = damaged art. Points are pixels from the draw point. Parts:
#   ('band', points)              a closed outline round a flat roof plane; a point (x, y, 0) leaves the edge from it
#                                 unpainted (another part of the building hides the roof there)
#   ('box', [L, F, R])            a parallelogram band from its left, front and right corner
#   ('ellipse', (cx, cy, rx, ry[, (lo, hi)])) a round roof; with (lo, hi) only between those columns (a neighbour hides the rest)
#   ('fix', points)               a filled rooftop fixture (hut, tank)
#   ('ridge', (x0, x1[, skips]))  the ridge and verges of a pitched roof: the top RIDGE_DEPTH rows of the art's
#                                 silhouette between columns x0 and x1; in a skip range (s0, s1) the line runs straight
#                                 under what stands there (a chimney, a mast)
# A dict {'T': ..., 'A': ...} in place of the data gives one design per theatre (None: no part there). Every frame of
# every theatre is designed on its own art (roofs-1290): a frame without an entry has no band, and that is the rule for
# a roof with no clear edge (a ruin, a wreck, a hut that is all roof). `audit.py check` measures each part against the
# art of its frame.
ROOFS = {
    'ABAN01': {0: [('ridge', (-121, -87)), ('ridge', (-84, -13))]},
    'ABAN02': {0: [('ridge', (-40, -18)), ('ridge', (77, 110))]},
    'ABAN04': {0: [('band', [(-31, -37), (-14, -44), (-13, -48), (2, -55), (21, -43), (41, -33), (55, -27), (67, -21), (35, -6)])]},
    'ABAN05': {0: [('ridge', (-39, 8)), ('ridge', (20, 35))]},
    'ABAN06': {0: [('ridge', (-30, 35))]},
    'ABAN07': {0: [('ridge', (-40, 40))]},
    'ABAN08': {0: [('box', [(-44, -25), (0, -3), (43, -24)])]},
    'ABAN09': {0: [('ridge', (-40, 30))]},
    'ABAN10': {0: [('box', [(-25, -22), (2, -9), (29, -22)])]},
    'ABAN11': {0: [('box', [(-30, -3), (0, 12), (22, 1)])]},
    'ABAN12': {0: [('ridge', (-30, 25))]},
    'ABAN13': {0: [('ridge', (-22, 18))]},
    'ABAN14': {0: [('box', [(-18, -2), (3, 8), (19, 0)])]},
    'ABAN15': {0: [('ridge', (-22, 18))]},
    'CA0002': {0: [('ridge', (-35, 35))]},
    'CA0003': {0: [('ridge', {'T': (-36, 36), 'A': (-36, 36, ((-22, -12),))})]},     # snow: under the vent pipe
    'CA0004': {0: [('band', [(-42, 7), (-10, -9), (13, 2), (-19, 18)])]},
    'CA0005': {0: [('band', [(-42, 8), (-5, -11), (13, -2), (-24, 17)])]},
    'CA0006': {0: [('band', [(-46, 11), (-3, -10), (17, 0), (-26, 21)])]},
    'CA0008': {0: [('band', [(-57, 27), (2, -2), (9, -3), (18, 5), (18, 11), (-4, 25), (-36, 40), (-60, 31)])]},
    'CA0010': {0: [('ridge', (-50, -8, ((-9, -9),))), ('ridge', (2, 62, ((34, 34),)))]},
    'CA0015': {0: [('box', [(-22, -7), (0, 4), (21, -6)])]},
    'CA0016': {0: [('box', [(-22, -31), (0, -20), (21, -30)])]},
    # The terrace's back edge and the helipad roof's front edge across the recess meet walls: no parapet, not painted.
    'CAHOSP': {0: [('band', {'T': [(-79, 30), (-57, 19, 0), (-5, 24), (5, 29), (5, 30), (-29, 47), (-46, 48), (-78, 32)],
                             'A': [(-79, 30), (-57, 19, 0), (-7, 23), (5, 30), (-5, 36), (-30, 47), (-46, 48), (-71, 36)]}),
                   ('band', [(-48, -4), (-25, -15), (-8, -7), (11, -16), (21, -8), (25, 12), (14, 18, 0), (-30, 18), (-48, 9)])],
               # Damaged: the lower terrace and the left of the helipad roof are broken; the right of the helipad roof stands.
               1: [('band', [(-42, -5, 0), (-34, -9, 0), (-19, -10, 0), (-8, -7), (11, -16), (21, -8), (25, 12), (14, 18, 0), (-30, 18, 0), (-42, 12, 0)])]},
    'CITY01': {0: [('box', [(-31, -43), (36, -10), (67, -25)]), ('fix', [(-15, -52), (-2, -59), (8, -54), (8, -50), (-6, -43), (-15, -47)])],
               1: [('box', [(-31, -41), (36, -8), (67, -23)])]},
    # The flat roof of the left block; its right side runs under the penthouse and is not painted.
    'CITY02': {0: [('band', [(-58, -29), (-35, -17), (-6, -31, 0), (-3, -56)]),
                   ('fix', [(-30, -55), (-21, -62), (-10, -59), (-10, -52), (-26, -47), (-30, -49)])]},
    'CITY03': {0: [('box', [(-40, -51), (29, -17), (59, -32)])]},
    'CITY04': {0: [('box', [(-22, -75), (9, -60), (21, -66)])]},
    'CITY05': {0: [('box', [(-20, -77), (17, -58), (37, -68)])]},
    'CITY07': {0: [('box', [(-44, -40), (34, -1), (61, -14)])]},
    'CITY08': {0: [('ridge', (-27, 24))]},
    'CITY09': {0: [('band', [(-27, -22), (1, -35), (29, -22), (0, -8)])]},
    'CITY10': {0: [('band', [(-43, -25), (0, -47), (46, -24), (2, -2)])]},
    'CITY11': {0: [('ellipse', (-11, -45, 22, 9, (-40, 3))), ('ellipse', (26, -47, 20, 10, (9, 60)))]},
    'CITY12': {0: [('ellipse', (-1, -60, 21, 9))]},
    'CITY13': {0: [('ellipse', (0, -61, 20, 8)), ('ellipse', (-21, -46, 13, 6, (-40, -24)))]},
    'CITY14': {0: [('ellipse', (0, -58, 21, 11))]},
    'CITY15': {0: [('box', [(-45, -6), (25, 29), (66, 9)])]},
    'CITY16': {0: [('box', [(-34, -51), (48, -10), (75, -23)])]},
    'CITY17': {0: [('band', [(-15, -79), (60, -79), (60, -43), (-15, -43)]),
                   ('band', [(-72, -14), (-37, -32, 0), (-21, -25, 0), (-21, 11)]),
                   ('fix', [(-13, -83), (1, -83), (1, -69), (-13, -69)])]},
    'CITY18': {0: [('band', [(-99, -12), (-63, 6), (-36, -8), (-23, 1), (56, -38), (-20, -63), (-78, -34), (-78, -23)]),
                   ('fix', [(-2, -38), (2, -41), (10, -41), (14, -38), (14, -27), (-2, -27)])]},
    'CITY19': {0: [('band', [(-39, 10), (-3, -8), (1, -8), (41, 12), (41, 15), (26, 24), (23, 24, 0), (-28, 16)])]},
    'CITY22': {0: [('ridge', (-35, 35))]},
}

TECH_TYPES = {
    'CAHOSP': dict(name='CAHOSP', image='CAHOSP', fw=3, fh=4, maxocc=0, height=2),
    'CITY19': dict(name='CITY19', image='CITY19', fw=2, fh=2, maxocc=0, height=1),
    'CA0008': dict(name='CA0008', image='CA0008', fw=2, fh=3, maxocc=0, height=1),
    'CAARAY': dict(name='CAARAY', image='CAARAY', fw=2, fh=2, maxocc=0, height=3),
}

RIDGE_DEPTH = 3        # rows of the silhouette a ridge paints
RIDGE_SAMPLES = 19     # points along a ridge (twice this, at most GARRISON_ROOF_MAX_POINTS = 40, per polygon)
BAND_IN = 1.6          # band reaches this far inside the outline (px)
BAND_OUT = 2.2         # ... and this far below a front edge: the parapet's outer face
BAND_MIX = 128         # band pixel brightness = own luma and its edge's median luma mixed (own share /256)
BAND_GAIN = 420        # ramp brightness = luma * gain / 256
FIX_GAIN = 360

# ---------------------------------------------------------------- barricade plates
PLATE_SAT = 8          # a barricade pixel this grey ...
PLATE_LIGHT = 60       # ... and at least this bright is plate metal, painted in the house ramp
PLATE_DARK = 60        # plate luma PLATE_DARK..PLATE_BRIGHT spans ramp brightness 20% .. 95%
PLATE_BRIGHT = 180


def luma_table(pal):
    top = max(max(c) for i, c in enumerate(pal) if i >= 1 and not (16 <= i <= 31)) or 1
    lum, sat = [0] * 256, [0] * 256
    for i, (r, g, b) in enumerate(pal):
        r, g, b = r * 255 // top, g * 255 // top, b * 255 // top
        lum[i] = (r * 77 + g * 150 + b * 29) >> 8
        hi, lo = max(r, g, b), min(r, g, b)
        sat[i] = 0 if hi == 0 else (hi - lo) * 255 // hi
    return lum, sat


def ramp(bright):
    """House ramp index (16 brightest .. 31 darkest) for a brightness 0..255."""
    bright = max(0, min(255, bright))
    return 16 + min(15, max(0, (255 - bright) * 15 // 255))


def bar_plate(f, pal):
    """{(x, y): index} of one barricade frame with its plate metal moved onto the house ramp."""
    lum, sat = luma_table(pal)
    out = {}
    for y in range(f['h']):
        for x in range(f['w']):
            v = f['pix'][y * f['w'] + x]
            if v == 0:
                continue
            if not (16 <= v <= 31) and sat[v] <= PLATE_SAT and lum[v] >= PLATE_LIGHT:
                t = (lum[v] - PLATE_DARK) * 256 // (PLATE_BRIGHT - PLATE_DARK)
                t = max(0, min(256, t))
                v = ramp((51 + t * 192 // 256))
            out[(x, y)] = v
    return out


# ---------------------------------------------------------------- roof polygons
def rnd(v):
    return int(math.floor(v + 0.5))


def roof_parts(name, frame, th=None):
    """[(kind, points, paint)]: kind 'band' (a closed outline) or 'fix' (a filled fixture); paint[i] is False where
    the edge from point i is left unpainted (another part of the building hides the roof there)."""
    out = []
    for kind, data in ROOFS.get(name, {}).get(frame, []):
        if isinstance(data, dict):              # one design per theatre ('T' temperate, 'A' snow); None = no part there
            data = data.get(th)
            if data is None:
                continue
        if kind == 'box':                       # left, front and right corner of a parallelogram roof
            (L, F, R) = data
            pts = [L, (L[0] + R[0] - F[0], L[1] + R[1] - F[1]), R, F]
            kind = 'band'
        elif kind == 'ellipse':                 # centre and radii, as 16 points
            cx, cy, rx, ry = data[:4]
            pts = [(rnd(cx + rx * math.cos(k * math.pi / 8)), rnd(cy + ry * math.sin(k * math.pi / 8))) for k in range(16)]
            if len(data) > 4:                   # (lo, hi): only the edges from points between these columns are painted
                lo, hi = data[4]
                pts = [(x, y) if lo <= x <= hi else (x, y, 0) for x, y in pts]
            kind = 'band'
        elif kind == 'ridge':
            pts = ridge_outline(name, frame, th, *data)
            kind = 'fix'
        else:
            pts = list(data)
        paint = [len(p) < 3 or p[2] != 0 for p in pts]
        out.append((kind, [(p[0], p[1]) for p in pts], paint))
    return out


def column_tops(name, frame, th, x0, x1, skips=()):
    """{x: the top row of the art's silhouette in column x}, pixels from the draw point; None where the column is
    empty. In a skip range the top is the straight line between its neighbours."""
    b = TYPES[name]
    W, H, fr = art(b, th)
    f = fr[frame]

    def top(x):
        fx = x + W // 2 - f['x']
        if not 0 <= fx < f['w']:
            return None
        for fy in range(f['h']):
            if f['pix'][fy * f['w'] + fx]:
                return fy + f['y'] - H // 2
        return None

    tops = {x: top(x) for x in range(x0 - 1, x1 + 2)}
    for s0, s1 in skips:
        a, c = tops[s0 - 1], tops[s1 + 1]
        for x in range(s0, s1 + 1):
            tops[x] = rnd(a + (c - a) * (x - s0 + 1) / (s1 - s0 + 2))
    return tops


def ridge_line(name, frame, th, x0, x1, skips=()):
    """The silhouette top between columns x0 and x1 as at most RIDGE_SAMPLES points, always split where it strays
    furthest from the line so far."""
    tops = column_tops(name, frame, th, x0, x1, skips)
    full = [(x, tops[x]) for x in range(x0, x1 + 1) if tops[x] is not None]
    keep = {0, len(full) - 1}
    while len(keep) < min(RIDGE_SAMPLES, len(full)):
        ks = sorted(keep)
        best, at = 0.5, None
        for a, c in zip(ks, ks[1:]):
            (xa, ya), (xc, yc) = full[a], full[c]
            for i in range(a + 1, c):
                x, y = full[i]
                e = abs(y - (ya + (yc - ya) * (x - xa) / (xc - xa)))
                if e > best:
                    best, at = e, i
        if at is None:
            break
        keep.add(at)
    return [full[i] for i in sorted(keep)]


def ridge_outline(name, frame, th, x0, x1, skips=()):
    """A ridge as the filled polygon the table holds: from two rows above the line to RIDGE_DEPTH rows below it."""
    ts = ridge_line(name, frame, th, x0, x1, skips)
    upper = [(x, t - 2) for x, t in ts]
    lower = [(x, t + RIDGE_DEPTH) for x, t in reversed(ts)]
    upper[0] = (upper[0][0] - 1, upper[0][1])
    upper[-1] = (upper[-1][0] + 1, upper[-1][1])
    lower[0] = (lower[0][0] + 1, lower[0][1])
    lower[-1] = (lower[-1][0] - 1, lower[-1][1])
    return upper + lower


def inside(pts, x, y):
    n = len(pts)
    c = False
    for i in range(n):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % n]
        if (y1 > y) != (y2 > y):
            xc = x1 + (y - y1) * (x2 - x1) / (y2 - y1)
            if x < xc:
                c = not c
    return c


def seg_dist(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    ll = dx * dx + dy * dy
    t = 0.0 if ll == 0 else max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / ll))
    px, py = a[0] + t * dx, a[1] + t * dy
    return math.hypot(x - px, y - py)


def roof_mask(f, W, H, pal, parts):
    """{(fx, fy): ramp index} in the frame's data rectangle (Garrison_Roof_Shape)."""
    lum, _ = luma_table(pal)
    w, h, pix = f['w'], f['h'], f['pix']
    ox, oy = f['x'] - W // 2, f['y'] - H // 2
    out = {}
    for kind, pts, paint in parts:
        n = len(pts)
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        if kind == 'fix':
            for fy in range(max(0, min(ys) - oy), min(h, max(ys) - oy + 1)):
                for fx in range(max(0, min(xs) - ox), min(w, max(xs) - ox + 1)):
                    v = pix[fy * w + fx]
                    if v and inside(pts, fx + ox, fy + oy):
                        out[(fx, fy)] = ramp(lum[v] * FIX_GAIN // 256)
            continue
        area = sum(pts[i][0] * pts[(i + 1) % n][1] - pts[(i + 1) % n][0] * pts[i][1] for i in range(n))
        front = []
        for i in range(n):
            dx, dy = pts[(i + 1) % n][0] - pts[i][0], pts[(i + 1) % n][1] - pts[i][1]
            ny = -dx if area > 0 else dx
            front.append(ny > 0.3 * math.hypot(dx, dy))
        hit = {}
        for fy in range(max(0, min(ys) - oy - 3), min(h, max(ys) - oy + 4)):
            for fx in range(max(0, min(xs) - ox - 3), min(w, max(xs) - ox + 4)):
                v = pix[fy * w + fx]
                if not v:
                    continue
                x, y = fx + ox, fy + oy
                best, edge = 1e9, -1
                for i in range(n):
                    if not paint[i]:
                        continue
                    d = seg_dist(x, y, pts[i], pts[(i + 1) % n])
                    if d < best:
                        best, edge = d, i
                if edge < 0:
                    continue
                if inside(pts, x, y):
                    ok = best <= BAND_IN
                else:
                    ok = best <= BAND_OUT and front[edge]
                if ok:
                    hit[(fx, fy)] = edge
        med = {}
        for i in range(n):
            ls = sorted(lum[pix[fy * w + fx]] for (fx, fy), e in hit.items() if e == i)
            med[i] = ls[len(ls) // 2] if ls else 0
        for (fx, fy), e in hit.items():
            own = lum[pix[fy * w + fx]]
            b = (own * BAND_MIX + med[e] * (256 - BAND_MIX)) // 256
            out[(fx, fy)] = ramp(b * BAND_GAIN // 256)
    return out


# ---------------------------------------------------------------- flag pole (Garrison_Flag_Base)
FLAG_BAND = 3           # the pole looks for a footing this many columns either side of the foundation middle
FLAG_INSET = 2          # the foot stands this far below the top of its footing
FLAG_BLOCK_W = 2        # a footing is solid art this many columns either side of the foot ...
FLAG_BLOCK_H = 6        # ... and this many rows down from it
FLAG_BLOCK_HOLES = 2    # transparent pixels allowed in that block

# (name, theatre, frame): (x, y) where the pole foot stands, pixels from the draw point, or None for no flag on that
# frame. Frames not listed use flag_auto(), as the engine does. GarrisonFlagTable in building.cpp.
FLAG_FIX = {
    ('ABAN05', 'A', 0): (4, -16),       # on the ridge, not on the chimney beside it
}


def flag_solid(f, c, row):
    """Is the art solid under a pole foot at column c, row `row` of the frame's data rectangle?"""
    holes = 0
    for y in range(row, row + FLAG_BLOCK_H):
        for x in range(c - FLAG_BLOCK_W, c + FLAG_BLOCK_W + 1):
            if not (0 <= x < f['w'] and 0 <= y < f['h']) or f['pix'][y * f['w'] + x] == 0:
                holes += 1
    return holes <= FLAG_BLOCK_HOLES


def flag_column_foot(f, c):
    """The highest row of column c where a pole foot has solid art under it, or -1. Thin art (a spar, an antenna,
    a broken wall edge) is passed over."""
    if not 0 <= c < f['w']:
        return -1
    for row in range(f['h']):
        if f['pix'][row * f['w'] + c] and flag_solid(f, c, row + FLAG_INSET):
            return row + FLAG_INSET
    return -1


def flag_auto(W, H, f, fw, fh):
    """Garrison_Flag_Base (building.cpp): the pole foot on the highest solid footing near the foundation middle."""
    mid_x = (fw - fh) * 12
    column = W // 2 + mid_x - f['x']
    best = None
    for dx in range(-FLAG_BAND, FLAG_BAND + 1):
        r = flag_column_foot(f, column + dx)
        if r >= 0 and (best is None or r < best[1] or (r == best[1] and abs(dx) < abs(best[0]))):
            best = (dx, r)
    reach = FLAG_BAND + 1
    while best is None and reach < f['w']:
        for dx in (-reach, reach):
            r = flag_column_foot(f, column + dx)
            if r >= 0 and (best is None or r < best[1]):
                best = (dx, r)
        reach += 1
    if best is None:
        return None
    return mid_x + best[0], f['y'] + best[1] - H // 2


def tech_flag_foot(fw, fh):
    """Flag_Anchor (building.cpp) for a tech structure: on the ground, 48 leptons inside the right corner cell."""
    return (rnd(((fw - 1) * 256 + 208 - 48) * 24 / 256), rnd(((fw - 1) * 256 + 208 + 48) * 12 / 256))


def flag_foot(name, th, frame):
    """Where the pole foot of this art frame stands, pixels from the draw point, or None for no flag."""
    b = TYPES[name]
    if b['maxocc'] <= 0:
        return tech_flag_foot(b['fw'], b['fh'])
    if (name, th, frame) in FLAG_FIX:
        return FLAG_FIX[(name, th, frame)]
    W, H, fr = art(b, th)
    return flag_auto(W, H, fr[frame], b['fw'], b['fh'])


# ---------------------------------------------------------------- sandbag ring (Garrison_Wall_Bags)
BAG_OUT = 4
BAG_PITCH = 24
N_, E_, S_, W_ = 1, 2, 4, 8


def bag_dir_bits(dx, dy):
    if dy == 0 or abs(dx) >= 4 * abs(dy):
        return (E_, W_) if dx > 0 else (W_, E_)
    if dx >= 0 and dy > 0:
        return (E_, W_)
    if dx >= 0 and dy < 0:
        return (N_, S_)
    if dx < 0 and dy < 0:
        return (W_, E_)
    return (S_, N_)


def outward(dx, dy):
    if dy == 0 or abs(dx) >= 4 * abs(dy):
        return (0, BAG_OUT + 2) if dx > 0 else (0, -(BAG_OUT + 2))
    if dx >= 0 and dy > 0:
        return (-2 * BAG_OUT, BAG_OUT)
    if dx >= 0 and dy < 0:
        return (2 * BAG_OUT, BAG_OUT)
    if dx < 0 and dy < 0:
        return (2 * BAG_OUT, -BAG_OUT)
    return (-2 * BAG_OUT, -BAG_OUT)


def line_meet(p, d1, q, d2):
    den = d1[0] * d2[1] - d1[1] * d2[0]
    if den == 0:
        return None
    s = ((q[0] - p[0]) * d2[1] - (q[1] - p[1]) * d2[0]) / den
    return (p[0] + s * d1[0], p[1] + s * d1[1])


# The sandbags hug the walls (roofs-1290, "Sandbags 2"). A box body: the two front runs stand just out from the
# camera-facing wall bases and meet at the body's front corner; they reach back to the back edges of the foundation,
# which meet at the draw point. The front corner is the corner of the barricade walls (slots.AUTO, GarrisonAutoV in
# building.cpp) unless WALL_FRONT names it: there the barricade V lies on a yard, apron or crate edge, not on the
# walls. RING holds the outline of a body that is not one box (face-on blocks, an L, the pod, the crashed hull),
# fitted to its wall bases: the front corners from left to right, then the corners behind the body from right to
# left. The side of a face-on block runs straight back, so the ring turns there without spreading out.
# Where a yard, forecourt, porch, fence or debris field lies in front of a wall, the segments that would stand on it
# are left out and the runs either side end there (frame_segments). GarrisonRingTable in building.cpp holds the
# ring of every type.
WALL_FRONT = {
    'ABAN05': (16, 40),     # the house corner, not the fenced yard in front of it
    'CA0002': (0, 36),      # the module, not the barrels and crates in front of it
    'CITY15': (26, 57),     # the shop corner, not the forecourt and porch beside it
}
RING = {
    'CA0001': ([(-48, 35), (-8, 55), (36, 32)], [(-20, 12)]),                        # hull edge, not the debris
    'CA0003': ([(-40, 23), (-16, 35), (16, 35), (38, 24)], [(14, 12), (-18, 12)]),   # pod, not the crate below it
    'CITY06': ([(-2, 53), (64, 62), (85, 52)], [(43, 31), (-2, 45)]),                # face-on blocks + east block
    'CITY08': ([(-25, 36), (24, 36)], [(24, 28), (-25, 28)]),                         # face-on block
    'CITY17': ([(-69, 35), (-20, 59), (62, 59)], [(62, 51), (-27, 14)]),             # low block + face-on tower
    'CITY18': ([(-99, 64), (-63, 82), (-36, 69), (-23, 77), (56, 38)], [(5, 12)]),   # L-shaped block
}


def ring_box(bx, by):
    """Corners L, F, R, T of a box body whose front corner is (bx, by) and whose back corner is the draw point."""
    lx = bx / 2 - by
    rx = by + bx / 2
    return [(rnd(lx), rnd(-lx / 2)), (bx, by), (rnd(rx), rnd(rx / 2)), (0, 0)], 3


def ring_points(name, fw, fh):
    """(corners, number of front corners): the front corners from left to right, then those behind the body from
    right to left."""
    if name in RING:
        front, back = RING[name]
        return list(front) + list(back), len(front)
    if name in WALL_FRONT:
        return ring_box(*WALL_FRONT[name])
    if name in slots.AUTO:
        return ring_box(*slots.AUTO[name][:2])
    return ring_box((fw - fh) * 24, (fw + fh) * 12 - 6)


def ring_segments(name, fw, fh):
    """[(x, y, next bit, previous bit, back)] relative to the draw point, in the order of the ring: the front runs
    from the left corner to the right corner, then the runs behind the body from the right corner round to the left
    one. The bits join a segment to the next and the previous one (wall connection bits N=1, E=2, S=4, W=8)."""
    pts, nfront = ring_points(name, fw, fh)
    n = len(pts)
    edges = [(pts[i], pts[(i + 1) % n]) for i in range(n)]
    off = []
    for a, b in edges:
        o = outward(b[0] - a[0], b[1] - a[1])
        off.append(((a[0] + o[0], a[1] + o[1]), (b[0] - a[0], b[1] - a[1])))
    corners = []
    for i in range(n):
        (p1, d1), (p2, d2) = off[i - 1], off[i]
        m = line_meet(p1, d1, p2, d2)
        corners.append(p2 if m is None else m)
    bags = []
    for i in range(n):
        a, b = corners[i], corners[(i + 1) % n]
        dx, dy = b[0] - a[0], b[1] - a[1]
        fwd, bwd = bag_dir_bits(dx, dy)
        pdx, pdy = a[0] - corners[i - 1][0], a[1] - corners[i - 1][1]
        _, pbwd = bag_dir_bits(pdx, pdy)
        count = max(1, (rnd(abs(dx)) + BAG_PITCH - 1) // BAG_PITCH)
        back = i >= nfront - 1
        for k in range(count):
            x = a[0] + dx * k / count
            y = a[1] + dy * k / count
            is_back = back and not (k == 0 and i == nfront - 1)
            bags.append((rnd(x), rnd(y), fwd, pbwd if k == 0 else bwd, is_back))
    return bags


def ring_bags(name, fw, fh):
    """[(x, y, frame, back)] of the whole ring, in the order of the ring."""
    return [(x, y, nb | pb, back) for x, y, nb, pb, back in ring_segments(name, fw, fh)]


def wall_bags(name, fw, fh):
    """ring_bags back to front, the order they are drawn in."""
    return sorted(ring_bags(name, fw, fh), key=lambda t: (t[1], t[0]))


BAG_FOOT_W = 8          # a segment's foot: this many columns either side of its ground point ...
BAG_FOOT_H = 8          # ... and this many rows down from it (the sprite reaches 8 rows below the ground point)
BAG_FRONT_REACH = 2     # a front segment is left out where art in these columns either side of its ground point ...
BAG_FRONT_CLEAR = 3     # ... reaches more than this many rows below it (the yard or fence stands in front of it),


def foot_cover(W, H, f, x, y):
    """Pixels of the foot of a segment standing at (x, y) that the art of this frame covers."""
    covered = 0
    for yy in range(y + H // 2 - f['y'], y + H // 2 - f['y'] + BAG_FOOT_H):
        for xx in range(x + W // 2 - f['x'] - BAG_FOOT_W, x + W // 2 - f['x'] + BAG_FOOT_W):
            if 0 <= xx < f['w'] and 0 <= yy < f['h'] and f['pix'][yy * f['w'] + xx]:
                covered += 1
    return covered


def bag_foot_hidden(W, H, f, x, y):
    """Does the art of this frame cover more than half of the foot of a segment standing at (x, y)? Such a segment
    behind the body is left out: it would show over a roof or through a wall with nothing to stand on."""
    return foot_cover(W, H, f, x, y) * 2 > BAG_FOOT_W * 2 * BAG_FOOT_H


def bag_front_blocked(W, H, f, x, y):
    """Does art stand where a front segment at (x, y) would go: below its ground point in its own columns, or under
    more than a quarter of its foot? A yard, forecourt, porch, fence or debris field in front of the wall; the
    segment is left out there."""
    fx, fy = x + W // 2 - f['x'], y + H // 2 - f['y']
    for xx in range(max(0, fx - BAG_FRONT_REACH), min(f['w'], fx + BAG_FRONT_REACH + 1)):
        for yy in range(max(0, fy + BAG_FRONT_CLEAR + 1), f['h']):
            if f['pix'][yy * f['w'] + xx]:
                return True
    return foot_cover(W, H, f, x, y) * 4 > BAG_FOOT_W * 2 * BAG_FOOT_H


def frame_segments(name, th, frame):
    """[(x, y, sandbag frame, back, shown)] of one art frame, in the order of the ring. A front segment with art in
    its way is left out (a gap); behind the body the ring is followed from each side corner only as far as its
    segments have a free foot on that frame's art, so no segment shows alone over a roof. A segment beside a gap
    loses its joint toward it: the run ends there."""
    b = TYPES[name]
    if b['maxocc'] <= 0:
        return []
    W, H, fr = art(b, th)
    f = fr[frame]
    ring = ring_segments(name, b['fw'], b['fh'])
    n = len(ring)
    gap = [not back and bag_front_blocked(W, H, f, x, y) for x, y, _, _, back in ring]
    backs = [i for i, bag in enumerate(ring) if bag[4]]
    hidden = [bag_foot_hidden(W, H, f, ring[i][0], ring[i][1]) for i in backs]
    first = hidden.index(True) if True in hidden else len(backs)
    last = len(backs) - 1 - hidden[::-1].index(True) if True in hidden else -1
    drop = set(backs[first:last + 1]) | set(i for i in range(n) if gap[i])
    out = []
    for i, (x, y, nb, pb, back) in enumerate(ring):
        frm = (0 if gap[(i + 1) % n] else nb) | (0 if gap[i - 1] else pb)
        out.append((x, y, frm, back, i not in drop))
    return out


def frame_bags(name, th, frame):
    """[(x, y, sandbag frame, back)] drawn on one art frame, back to front."""
    return sorted(((x, y, frm, back) for x, y, frm, back, shown in frame_segments(name, th, frame) if shown),
                  key=lambda t: (t[1], t[0]))


def frame_gaps(name, th, frame):
    """The front segments left out on this art frame, [(x, y)]."""
    return [(x, y) for x, y, frm, back, shown in frame_segments(name, th, frame) if not back and not shown]


# ---------------------------------------------------------------- composite
BAG_ANCHOR = (0, -12)
TYPES = {b['name']: b for b in garrisonables()}
TYPES.update(TECH_TYPES)
_ART_INI = {}


def art_pal(name, th):
    """The palette the engine draws this type's art with: the theatre's terrain palette where art.ini says
    TerrainPalette=, else the unit palette."""
    if not _ART_INI:
        parse(data_file('art.ini'), _ART_INI)
    kv = {k.lower(): v for k, v in _ART_INI.get(TYPES[name]['image'], {}).items()}
    terrain = kv.get('terrainpalette', '').lower() in ('yes', 'true', '1')
    return THEATER[th]['iso' if terrain else 'unit']


def theatres(name):
    return [t for t in 'TA' if theater_file(TYPES[name]['image'], t)]


def tile(b, th, rgb, look=True, damaged=False, overlay=False, bare=False):
    """One structure as the engine draws it while a house holds it: look=False leaves the house colour off the roof
    and the plates, bare=True is the art alone. The canvas carries .P, the draw point."""
    name = b['name']
    T = THEATER[th]
    W, H, fr = art(b, th)
    fw, fh = b['fw'], b['fh']
    n = len(fr)
    upal = remap_pal(T['unit'], rgb)
    apal = art_pal(name, th)
    fi = 1 if damaged and n > 2 else 0
    f = fr[fi]
    shadow = fr[n // 2 + fi]
    garrison = b['maxocc'] > 0
    bags = frame_bags(name, th, fi)
    xs = [x for x, _, _, _ in bags] or [0]
    ys = [y for _, y, _, _ in bags] or [0]
    fb = flag_foot(name, th, fi)
    fx, fy = fb if fb else (0, 0)
    left = min(-W // 2 + f['x'], min(xs) - 28, fx - 4) - 4
    right = max(-W // 2 + f['x'] + f['w'], max(xs) + 28, fx + 24) + 4
    top = min(-H // 2 + f['y'], fy - 40, min(ys) - 40) - 4
    bottom = max(-H // 2 + f['y'] + f['h'], max(ys) + 16, fy + 4) + 4
    cv = Canvas(right - left, bottom - top + 9, T['ground'])
    P = (-left, -top + 9)
    cv.P = P
    SW_, SH_, sand = SAND[th]

    def bag(x, y, frm):
        cv.blit(SW_, SH_, sand[frm], upal, P[0] + x + BAG_ANCHOR[0], P[1] + y + BAG_ANCHOR[1])

    if not bare and not overlay:
        for x, y, frm, back in bags:
            if back:
                bag(x, y, frm)
    cv.blit(W, H, shadow, None, P[0], P[1], shadow=True)
    cv.blit(W, H, f, apal, P[0], P[1])
    if bare or overlay:
        return cv
    if look:
        for (x, y), idx in roof_mask(f, W, H, apal, roof_parts(name, fi, th)).items():
            cv.put(P[0] - W // 2 + f['x'] + x, P[1] - H // 2 + f['y'] + y, upal[idx])
    if garrison:
        lay = slots.layout(name, fw, fh, b['maxocc'])
        for k, (face, x, y) in sorted(enumerate(lay), key=lambda e: (e[1][2], e[1][1])):
            fi2 = (k % 2) * 12 + face * 4 + (2 if damaged else 0) + 1
            bf = BAR[fi2]
            if look:
                painted = bar_plate(bf, T['unit'])
                bf = dict(bf, pix=bytes(painted.get((i % bf['w'], i // bf['w']), 0) for i in range(bf['w'] * bf['h'])))
            cv.blit(BW, BH, bf, upal, P[0] + x, P[1] + y - 4)
        for x, y, frm, back in bags:
            if not back:
                bag(x, y, frm)
    if fb:
        fl = FLAG[2 + (7 if damaged else 0)]
        cv.blit(FW, FH, fl, upal, P[0] + fb[0] + FW // 2 - 1, P[1] + fb[1] + FH // 2 - 36)
    return cv


COLOURS = [('GOLD', (232, 176, 40)), ('RED', (220, 32, 24)), ('BLUE', (48, 104, 240)), ('GREEN', (64, 192, 64)), ('PURPLE', (150, 60, 200))]


def proof(out, names):
    """One sheet per type: plain art and the held look, normal and damaged, per theatre."""
    os.makedirs(out, exist_ok=True)
    for name in names:
        b = TYPES[name]
        tiles = []
        for th in theatres(name):
            for dmg in (False, True):
                t = tile(b, th, COLOURS[1][1], damaged=dmg, bare=True)
                label(t, name + ' ' + th + (' DAMAGED' if dmg else ' NORMAL') + ' ART')
                tiles.append(t)
                t = tile(b, th, COLOURS[1][1], damaged=dmg)
                label(t, name + ' ' + th + (' DAMAGED' if dmg else ' NORMAL') + ' HELD')
                tiles.append(t)
        sheet(tiles, 4).save(os.path.join(out, name.lower() + '.png'), 3)
        print(name)


# ---------------------------------------------------------------- the C++ tables
def emit_roofs():
    """One row per part, points as "x,y x,y ..." from the draw point; a part that differs between the temperate and
    the snow art gets one row per theatre."""
    print('static GarrisonRoofStruct const GarrisonRoofs[] = {')
    for name in sorted(ROOFS):
        ths = theatres(name)
        for frame in sorted(ROOFS[name]):
            rows = []
            for t in ths:
                for kind, pts, paint in roof_parts(name, frame, t):
                    s = ' '.join('%d,%d' % p + ('' if ok else '!') for p, ok in zip(pts, paint))
                    rows.append((t, kind, s))
            both = len(ths) == 2 and [r[1:] for r in rows if r[0] == 'T'] == [r[1:] for r in rows if r[0] == 'A']
            for t, kind, s in rows:
                if both and t == 'A':
                    continue
                tc = '0' if len(ths) == 1 or both else "'%s'" % t
                print('\t{ "%s", %s, %d, %s, "%s" },' % (name, tc, frame, 'true' if kind == 'fix' else 'false', s))
    print('};')


def emit_flags():
    """One row per art frame whose pole does not stand where the footing rule puts it (FLAG_FIX)."""
    print('static GarrisonFlagStruct const GarrisonFlagTable[] = {')
    for (name, th, frame), foot in sorted(FLAG_FIX.items()):
        tc = '0' if len(theatres(name)) == 1 else "'%s'" % th
        if foot is None:
            print('	{ "%s", %s, %d, false, 0, 0 },' % (name, tc, frame))
        else:
            print('	{ "%s", %s, %d, true, %d, %d },' % (name, tc, frame, foot[0], foot[1]))
    print('};')


def emit_rings():
    print('static GarrisonRingStruct const GarrisonRingTable[] = {')
    for name in sorted(TYPES):
        b = TYPES[name]
        if b['maxocc'] <= 0:
            continue
        pts, nfront = ring_points(name, b['fw'], b['fh'])
        print('\t{ "%s", %d, %d, { %s } },' % (name, nfront, len(pts), ', '.join('Point2D(%d, %d)' % p for p in pts)))
    print('};')


def emit():
    emit_rings()
    print()
    emit_flags()
    print()
    emit_roofs()


if __name__ == '__main__':
    mode = sys.argv[1] if len(sys.argv) > 1 else 'proof'
    if mode == 'emit':
        emit()
    else:
        out = sys.argv[2] if len(sys.argv) > 2 else (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\garrison_accent\\proof')
        proof(out, sys.argv[3].split(',') if len(sys.argv) > 3 else sorted(TYPES))
