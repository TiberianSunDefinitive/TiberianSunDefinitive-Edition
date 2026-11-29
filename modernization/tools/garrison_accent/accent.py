"""accent.py: garrison house colour (roof accent and window barricades) and the closed sandbag ring, as building.cpp
draws them.

Python twin of Garrison_Roof_Shape, Garrison_Barricade_House_Shape and Garrison_Wall_Bags in
OpenTS-src/code/building.cpp.

    py -I accent.py proof [OUTDIR] [NAMES]     proof sheets: plain, five house colours, damaged, beside the RA2 crop
    py -I accent.py overlay [OUTDIR] [NAMES]   the roof outlines and fixtures drawn over the art, for tuning
    py -I accent.py lift NAMES                 suggested roof lifts for V-walled box types (silhouette match)
    py -I accent.py emit                       the C++ table GarrisonRoofs[] for building.cpp
    py -I accent.py compare [OUTDIR] [NAMES]   j22 sheets: the 0.2.20 look beside the new one in three colours, per theatre

The roof accent is designed per art frame in ROOFS below: a parapet outline (a closed polygon round the roof, drawn as
one continuous band) and rooftop fixtures (filled polygons). Coordinates are pixels from the building's draw point,
the centre of the art canvas. A box type with a wall V in slots.AUTO can give its outline as a lift: the wall V raised
by that many pixels, closed by the parallel back edges. A cap ('cap', (x0, x1, depth)) is a fixture over the top rows
of the art's silhouette between two columns, for pitched roofs and glass modules; emit writes it out as an ordinary
polygon, one per theatre where the temperate and snow silhouettes differ. Types and frames not in ROOFS get no roof
accent.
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
# name: {frame: [('band', points) | ('band', lift) | ('fix', points), ...]}; frame 0 = normal art, 1 = damaged art.
ROOFS = {
    'CITY01': {0: [('band', 60), ('fix', [(-15, -52), (-2, -59), (8, -54), (8, -50), (-6, -43), (-15, -47)])],
               1: [('band', 58)]},
    'CITY03': {0: [('band', 72)]},
    'CITY07': {0: [('band', 60)]},
    'CITY09': {0: [('band', 39)]},
    'CITY10': {0: [('band', 45)]},
    'CITY14': {0: [('band', 73)]},
    'CITY16': {0: [('band', 67)]},
    'CITY09': {0: [('box', [(-26, -21), (-1, -9), (24, -21)])]},
    'CITY14': {0: [('ellipse', (0, -58, 21, 11))]},
    'CITY17': {0: [('band', [(-15, -79), (60, -79), (60, -43), (-15, -43)]),
                   ('band', [(-69, -16), (-37, -32), (-20, -24, 0), (-20, 8)]),
                   ('fix', [(-13, -83), (1, -83), (1, -69), (-13, -69)])]},
    'CITY18': {0: [('band', [(-99, -12), (-63, 6), (-36, -8), (-23, 1), (56, -38), (-20, -63), (-78, -34), (-78, -23)]),
                   ('fix', [(-2, -38), (2, -41), (10, -41), (14, -38), (14, -27), (-2, -27)])]},
    # j22: the remaining garrisonable types
    'CITY02': {0: [('band', [(-56, -30), (-31, -17), (24, -44), (26, -51), (14, -55), (-1, -57)]),
                   ('fix', [(-30, -55), (-21, -62), (-10, -59), (-10, -52), (-26, -47), (-30, -49)])]},
    'CITY06': {0: [('cap', (-54, 75, 3))]},
    'CITY08': {0: [('cap', (-28, 14, 3))]},
    'CITY04': {0: [('band', 105)]},
    'CITY05': {0: [('band', 112)]},
    'CITY11': {0: [('ellipse', (-12, -43, 20, 10)), ('ellipse', (27, -48, 19, 9, 8))]},
    'CITY12': {0: [('ellipse', (-2, -61, 22, 7))]},
    'CITY13': {0: [('ellipse', (1, -60, 19, 7)), ('ellipse', (-21, -46, 13, 6))]},
    'CITY22': {0: [('cap', (-35, 35, 3))]},
    'ABAN01': {0: [('cap', (-130, 14, 3))]},
    'ABAN02': {0: [('cap', (-40, -16, 3)), ('cap', (56, 110, 3))]},
    'ABAN03': {0: [('cap', (-105, 35, 3))]},
    'ABAN05': {0: [('cap', (-60, 35, 3))]},
    'ABAN07': {0: [('cap', (-40, 40, 3))]},
    'ABAN12': {0: [('cap', (-30, 25, 3))]},
    'CITY15': {0: [('band', 27)]},
    'ABAN04': {0: [('band', 69)]},
    'ABAN06': {0: [('cap', (-30, 35, 3))]},
    'ABAN08': {0: [('band', 46)]},
    'ABAN09': {0: [('cap', (-40, 30, 3))]},
    'ABAN10': {0: [('band', 40)]},
    'ABAN11': {0: [('band', 25)]},
    'ABAN13': {0: [('band', 12)]},
    'ABAN14': {0: [('band', 13)]},
    'ABAN15': {0: [('band', 13)]},
    'CA0001': {0: [('cap', (-45, 45, 3))]},
    'CA0002': {0: [('cap', (-37, 37, 3))]},
    'CA0003': {0: [('cap', (-40, 40, 3))]},
    'CA0010': {0: [('cap', (-50, -8, 3)), ('cap', (2, 62, 3))]},
    'CA0004': {0: [('band', 12)]},
    'CA0005': {0: [('band', 10)]},
    'CA0006': {0: [('band', 10)]},
    'CA0015': {0: [('band', 15)]},
    'CA0016': {0: [('band', 39)]},
}

# Damaged art that keeps the roof of the normal art: the same parts on frame 1 (caps follow the damaged silhouette).
DAMAGED_SAME = ['CITY02', 'CITY08', 'CITY22', 'CA0001', 'CA0003', 'CA0004', 'CA0005', 'CA0015']
for _n in DAMAGED_SAME:
    ROOFS[_n][1] = list(ROOFS[_n][0])

# Captured tech structures (structs-1128): the roof band in the owner's colour, as for a garrisoned building, so
# ownership reads without the flag. Outlines are the convex hulls of each roof's pixels (closed over the speckle
# of its shading), found with the roof's palette indices; the pad of the array is drawn by hand, its back edges unpainted.
# Frame 0 is the art, frame 1 the damaged art; the rubble frame has none.
HOSP_T = [[(-79, 30), (-57, 19), (-5, 24), (5, 29), (5, 30), (-29, 47), (-46, 48), (-78, 32)],
          [(-44, -8), (-27, -16), (12, -16), (24, -6), (28, 11), (12, 19), (-28, 19), (-44, 11)]]
HOSP_A = [[(-79, 30), (-57, 19), (-7, 23), (5, 30), (-5, 36), (-30, 47), (-46, 48), (-71, 36)],
          [(-44, -8), (-39, -17), (12, -16), (24, -6), (28, 11), (13, 18), (-28, 19), (-44, 11)]]
MECH_BAY = [(-39, 10), (-3, -8), (1, -8), (41, 12), (41, 15), (26, 24), (23, 24), (-28, 16)]
HOVEL = [(-57, 27), (2, -2), (9, -3), (18, 5), (18, 11), (-4, 25), (-36, 40), (-60, 31)]
ARRAY_PAD = [(-42, 21, 0), (2, -1, 0), (42, 23), (-1, 45)]
TECH_ROOFS = {
    'CAHOSP': {f: [('band', {'T': a, 'A': b}) for a, b in zip(HOSP_T, HOSP_A)] for f in (0, 1)},
    'CITY19': {0: [('band', MECH_BAY)], 1: [('band', MECH_BAY)]},
    'CA0008': {0: [('band', HOVEL)], 1: [('band', HOVEL)]},
    'CAARAY': {0: [('band', ARRAY_PAD)], 1: [('band', ARRAY_PAD)]},
}
TECH_TYPES = {
    'CAHOSP': dict(name='CAHOSP', image='CAHOSP', fw=3, fh=4, maxocc=0, height=2),
    'CITY19': dict(name='CITY19', image='CITY19', fw=2, fh=2, maxocc=0, height=1),
    'CA0008': dict(name='CA0008', image='CA0008', fw=2, fh=3, maxocc=0, height=1),
    'CAARAY': dict(name='CAARAY', image='CAARAY', fw=2, fh=2, maxocc=0, height=3),
}
ROOFS.update(TECH_ROOFS)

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
def lift_outline(name, lift):
    """Closed outline of a box roof: the wall V of the type raised by lift, closed by the parallel back edges."""
    bx, by, l, r = slots.AUTO[name]
    F = (bx, by - lift)
    L = (bx - l, by - lift - l // 2)
    R = (bx + r, by - lift - r // 2)
    T = (L[0] + R[0] - F[0], L[1] + R[1] - F[1])
    return [L, T, R, F]


def roof_parts(name, frame, th=None):
    """[(kind, points)]: kind 'band' (a closed outline) or 'fix' (a filled fixture). A point (x, y, 0) leaves the
    edge from it unpainted (where another part of the building hides the roof)."""
    out = []
    for kind, data in ROOFS.get(name, {}).get(frame, []):
        if kind == 'box':                       # left, front and right corner of a parallelogram roof
            (L, F, R) = data
            pts = [L, (L[0] + R[0] - F[0], L[1] + R[1] - F[1]), R, F]
            kind = 'band'
        elif kind in ('ellipse', 'dome'):       # centre and radii, as 16 points; a fifth value hides the edges left of it
            cx, cy, rx, ry = data[:4]
            pts = [(rnd(cx + rx * math.cos(k * math.pi / 8)), rnd(cy + ry * math.sin(k * math.pi / 8))) for k in range(16)]
            if len(data) > 4:
                pts = [(x, y, 0) if x < data[4] else (x, y) for x, y in pts]
            kind = 'band' if kind == 'ellipse' else 'fix'
        elif kind == 'cap':                     # (x0, x1, depth): the top `depth` rows of the silhouette, as a fixture
            pts = cap_outline(name, frame, *data, th=th)
            kind = 'fix'
        elif isinstance(data, dict):            # one outline per theatre ('T' temperate, 'A' snow)
            pts = list(data.get(th) or data['T'])
        elif isinstance(data, int):
            pts = lift_outline(name, data)
        else:
            pts = list(data)
        paint = [len(p) < 3 or p[2] != 0 for p in pts]
        out.append((kind, [(p[0], p[1]) for p in pts], paint))
    return out


CAP_SAMPLES = 19        # points along the top of a cap (twice this, at most GARRISON_ROOF_MAX_POINTS = 40, per polygon)


def cap_outline(name, frame, x0, x1, depth, th=None):
    """Polygon round the top `depth` rows of the art's silhouette between columns x0 and x1 (pixels from the draw
    point), simplified to CAP_SAMPLES points a side; written into the table as an ordinary fixture."""
    b = TYPES[name]
    th = th or ('T' if theater_file(b['image'], 'T') else 'A')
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

    full = [(x, top(x)) for x in range(x0, x1 + 1)]
    full = [(x, t) for x, t in full if t is not None]
    # The contour simplified to CAP_SAMPLES points, always splitting where it strays furthest from the line so far.
    keep = {0, len(full) - 1}
    while len(keep) < min(CAP_SAMPLES, len(full)):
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
    ts = [full[i] for i in sorted(keep)]
    upper = [(x, t - 2) for x, t in ts]
    lower = [(x, t + depth) for x, t in reversed(ts)]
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
        if kind == 'fix':
            for fy in range(h):
                for fx in range(w):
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
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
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


def suggest_lift(name, frame):
    """Lifts whose back edges best follow the top of the art's silhouette: [(share of columns, lift)]."""
    b = TYPES[name]
    th = 'T' if theater_file(b['image'], 'T') else 'A'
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

    bx, by, l, r = slots.AUTO[name]
    tops = {x: top(x) for x in range(bx - l, bx + r + 1)}
    res = []
    for lift in range(4, by + H // 2):
        L, T, R, F = lift_outline(name, lift)
        n = 0
        for x in range(L[0], R[0] + 1):
            yb = L[1] - (x - L[0]) // 2 if x <= T[0] else T[1] + (x - T[0]) // 2
            t = tops.get(x)
            if t is not None and abs(t - yb) <= 1:
                n += 1
        res.append((round(n / (R[0] - L[0] + 1), 2), lift))
    res.sort(reverse=True)
    return res[:3]


# ---------------------------------------------------------------- sandbag ring (Garrison_Wall_Bags)
BAG_OUT = 4
BAG_PITCH = 24
N_, E_, S_, W_ = 1, 2, 4, 8


def rnd(v):
    return int(math.floor(v + 0.5))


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


# Ring outlines where the barricade walls are not the body's ground contact: the front corners of the habitable body
# from left to right, pixels from the draw point (the back corner is completed as for the wall ends). GarrisonRingTable.
RING = {
    'CA0002': [(-32, 28), (-16, 38), (16, 38), (32, 28)],     # the habitat module on its stilts, not the courtyard
    'ABAN02': [(-36, 37), (62, 86), (108, 63)],               # the whole church, not the right-hand annex alone
    'ABAN03': [(-100, 46), (-59, 66), (26, 24)],              # the house's left wall, not the lamp post beside it
    'CITY15': [(-45, 21), (38, 62), (62, 50)],                # the shop, not the planted forecourt under the canopy
    'CA0010': [(-46, 19), (-1, 42), (46, 22)],                # the module and the hall behind it
}
# Back corners (right to left) where the completed back corner would take in empty ground behind a low annex.
RING_BACK = {
    'CA0010': [(0, 0), (-20, 4)],
}


def ring_points(name, fw, fh):
    segs = slots.type_segments(name, fw, fh)
    ends = []
    for s in sorted(segs, key=lambda s: s[1]):
        a = slots.seg_point(s, 0)
        b = slots.seg_point(s, s[3])
        for p in (a, b):
            if not ends or ends[-1] != p:
                ends.append(p)
    if name in RING:
        ends = list(RING[name])
    if name in RING_BACK:
        return ends + list(RING_BACK[name]), len(ends)
    L, R = ends[0], ends[-1]
    T = ((L[0] + R[0]) / 2 + (L[1] - R[1]), (L[1] + R[1]) / 2 - (R[0] - L[0]) / 4)
    return ends + [T], len(ends)


def wall_bags(name, fw, fh):
    """[(x, y, frame, back)] relative to the draw point, back to front."""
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
            frame = fwd | (pbwd if k == 0 else bwd)
            is_back = back and not (k == 0 and i == nfront - 1)
            bags.append((rnd(x), rnd(y), frame, is_back))
    bags.sort(key=lambda t: (t[1], t[0]))
    return bags


# ---------------------------------------------------------------- composite
BAG_ANCHOR = (0, -12)
TYPES = {b['name']: b for b in garrisonables()}
TYPES.update(TECH_TYPES)


def tile(b, th, rgb, look=True, damaged=False, overlay=False):
    """One garrisoned structure: look=False is the plain art with grey plates (no house colour but the flag)."""
    T = THEATER[th]
    W, H, fr = art(b, th)
    fw, fh = b['fw'], b['fh']
    n = len(fr)
    upal = remap_pal(T['unit'], rgb)
    fi = 1 if damaged and n > 2 else 0
    f = fr[fi]
    shadow = fr[n // 2 + fi]
    bags = wall_bags(b['name'], fw, fh)
    xs = [x for x, _, _, _ in bags]
    ys = [y for _, y, _, _ in bags]
    left = min(-W // 2 + f['x'], min(xs) - 28) - 4
    right = max(-W // 2 + f['x'] + f['w'], max(xs) + 28) + 4
    fb = flag_base(W, H, f, fw, fh)
    top = min(-H // 2 + f['y'], fb[1] - 40, min(ys) - 40) - 4
    bottom = max(-H // 2 + f['y'] + f['h'], max(ys) + 16) + 4
    cv = Canvas(right - left, bottom - top + 9, T['ground'])
    P = (-left, -top + 9)
    SW_, SH_, sand = SAND[th]

    def bag(x, y, frm):
        cv.blit(SW_, SH_, sand[frm], upal, P[0] + x + BAG_ANCHOR[0], P[1] + y + BAG_ANCHOR[1])

    for x, y, frm, back in bags:
        if back:
            bag(x, y, frm)
    cv.blit(W, H, shadow, None, P[0], P[1], shadow=True)
    cv.blit(W, H, f, T['iso'], P[0], P[1])
    parts = roof_parts(b['name'], fi, th)
    if look and not overlay:
        for (x, y), idx in roof_mask(f, W, H, T['iso'], parts).items():
            cv.put(P[0] - W // 2 + f['x'] + x, P[1] - H // 2 + f['y'] + y, upal[idx])
    if overlay:
        for kind, pts, paint in parts:
            col = (255, 0, 255) if kind == 'band' else (0, 255, 255)
            for i in range(len(pts)):
                a, c = pts[i], pts[(i + 1) % len(pts)]
                steps = max(abs(c[0] - a[0]), abs(c[1] - a[1]), 1)
                for s in range(steps + 1):
                    cv.put(P[0] + rnd(a[0] + (c[0] - a[0]) * s / steps), P[1] + rnd(a[1] + (c[1] - a[1]) * s / steps), col)
        return cv
    lay = slots.layout(b['name'], fw, fh, b['maxocc'])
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
    fl = FLAG[2 + (7 if damaged else 0)]
    cv.blit(FW, FH, fl, upal, P[0] + fb[0] + FW // 2 - 1, P[1] + fb[1] + FH // 2 - 36)
    return cv


def read_png(path):
    d = open(path, 'rb').read()
    w, h, depth, ctype = struct.unpack('>IIBB', d[16:26])
    assert depth == 8 and ctype in (2, 6)
    bpp = 3 if ctype == 2 else 4
    i, idat = 8, b''
    while i < len(d):
        n = struct.unpack('>I', d[i:i + 4])[0]
        if d[i + 4:i + 8] == b'IDAT':
            idat += d[i + 8:i + 8 + n]
        i += 12 + n
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev, p = [], bytearray(stride), 0
    for _ in range(h):
        ft = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ft == 1:
                line[x] = (line[x] + a) & 255
            elif ft == 2:
                line[x] = (line[x] + b) & 255
            elif ft == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif ft == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else (b if pb <= pc else c))) & 255
        rows.append([tuple(line[x * bpp:x * bpp + 3]) for x in range(w)])
        prev = line
    return w, h, rows


def ref_tile(x0, y0, x1, y1, name):
    _, _, rows = read_png(REF)
    cv = Canvas(x1 - x0, y1 - y0 + 9)
    for y in range(y0, y1):
        for x in range(x0, x1):
            cv.put(x - x0, y - y0 + 9, rows[y][x])
    label(cv, name)
    return cv


PROOF = ['CITY01', 'CITY06', 'CITY09', 'CITY10', 'CITY14', 'CITY17', 'CITY18', 'CA0002']
COLOURS = [('GOLD', (232, 176, 40)), ('RED', (220, 32, 24)), ('BLUE', (48, 104, 240)), ('GREEN', (64, 192, 64)), ('PURPLE', (150, 60, 200))]


def proof(out, names):
    os.makedirs(out, exist_ok=True)
    ref = [ref_tile(36, 40, 176, 150, 'RA2 REFERENCE'), ref_tile(330, 290, 450, 425, 'RA2 REFERENCE')]
    for name in names:
        b = TYPES[name]
        th = 'T' if theater_file(b['image'], 'T') else 'A'
        tiles = list(ref)
        t = tile(b, th, COLOURS[2][1], look=False)
        label(t, name + ' PLAIN')
        tiles.append(t)
        for cn, rgb in COLOURS:
            t = tile(b, th, rgb)
            label(t, name + ' ' + cn)
            tiles.append(t)
        t = tile(b, th, COLOURS[1][1], damaged=True)
        label(t, name + ' DAMAGED')
        tiles.append(t)
        sheet(tiles, 3).save(os.path.join(out, name.lower() + '.png'), 2)
        print(name)


def overlay(out, names):
    os.makedirs(out, exist_ok=True)
    for name in names:
        b = TYPES[name]
        th = 'T' if theater_file(b['image'], 'T') else 'A'
        tiles = []
        for dmg in (False, True):
            t = tile(b, th, COLOURS[2][1], damaged=dmg, overlay=True)
            label(t, name + (' D' if dmg else ''))
            tiles.append(t)
        sheet(tiles, 2).save(os.path.join(out, 'ov_' + name.lower() + '.png'), 3)


def emit():
    """The C++ table: one row per part, points as "x,y x,y ..." from the draw point. A part that comes out
    differently on the temperate and the snow art (a cap on a silhouette that differs) gets one row per theatre."""
    print('static GarrisonRoofStruct const GarrisonRoofs[] = {')
    for name in sorted(ROOFS):
        ths = [t for t in 'TA' if theater_file(TYPES[name]['image'], t)]
        for frame in sorted(ROOFS[name]):
            per = {t: roof_parts(name, frame, t) for t in ths}
            for i in range(len(per[ths[0]])):
                rows = [(t, per[t][i]) for t in ths]
                if len(rows) == 1 or rows[0][1] == rows[1][1]:
                    rows = [(None, rows[0][1])]
                for t, (kind, pts, paint) in rows:
                    s = ' '.join('%d,%d' % p + ('' if ok else '!') for p, ok in zip(pts, paint))
                    tc = '0' if t is None else "'%s'" % t
                    print('\t{ "%s", %s, %d, %s, "%s" },' % (name, tc, frame, 'true' if kind == 'fix' else 'false', s))
    print('};')


# The 0.2.20 state, for the before half of the compare sheets.
OLD_ROOFS = ('CITY01', 'CITY03', 'CITY07', 'CITY09', 'CITY10', 'CITY14', 'CITY16', 'CITY17', 'CITY18')
J22 = sorted(n for n in ROOFS if n not in OLD_ROOFS)


def compare(out, names):
    os.makedirs(out, exist_ok=True)
    for name in names:
        b = TYPES[name]
        tiles = []
        for th in [t for t in 'TA' if theater_file(b['image'], t)]:
            saved = (ROOFS.pop(name, None) if name not in OLD_ROOFS else None, RING.pop(name, None), RING_BACK.pop(name, None))
            t = tile(b, th, COLOURS[1][1])
            label(t, name + th + ' 0.2.20')
            tiles.append(t)
            if saved[0] is not None:
                ROOFS[name] = saved[0]
            if saved[1] is not None:
                RING[name] = saved[1]
            if saved[2] is not None:
                RING_BACK[name] = saved[2]
            for cn, rgb in (COLOURS[1], COLOURS[2], COLOURS[3]):
                t = tile(b, th, rgb)
                label(t, name + th + ' NEW ' + cn)
                tiles.append(t)
            if 1 in ROOFS.get(name, {}):
                t = tile(b, th, COLOURS[1][1], damaged=True)
                label(t, name + th + ' NEW DAMAGED')
                tiles.append(t)
            else:
                tiles.append(Canvas(4, 4, (0, 0, 0)))
        sheet(tiles, 5).save(os.path.join(out, 'j22_' + name.lower() + '.png'), 2)
        print(name)


if __name__ == '__main__':
    mode = sys.argv[1] if len(sys.argv) > 1 else 'proof'
    if mode == 'emit':
        emit()
    elif mode == 'compare':
        out = sys.argv[2] if len(sys.argv) > 2 else (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\garrison_accent\\proof')
        compare(out, sys.argv[3].split(',') if len(sys.argv) > 3 else J22)
    elif mode == 'lift':
        for name in sys.argv[2].split(','):
            print(name, suggest_lift(name, 0), suggest_lift(name, 1))
    else:
        out = sys.argv[2] if len(sys.argv) > 2 else (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\garrison_accent\\proof')
        names = sys.argv[3].split(',') if len(sys.argv) > 3 else PROOF
        (overlay if mode == 'overlay' else proof)(out, names)
