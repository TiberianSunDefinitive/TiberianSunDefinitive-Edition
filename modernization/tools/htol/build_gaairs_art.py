"""Build custom GDI Airstrip (GAAIRS) SHP artwork combining GTHPAD + GTDROP + reference layout.

Foundation=4x3 (Width=4 NW->SE along +X, Height=3 NE->SW along +Y), RunwayFacing=E (+X).
Canvas W=288, H=200 with isometric (0,0) north corner at center (OX=144, OY=100).

Outputs (to C:/Westwood/SUN-dev/game-src/PCACHE/):
  - GTAIRSBB.SHP : 6f flat NW circular turnaround pad + hazard bar + segmented asphalt runway + SE '23' threshold
  - GTAIRS.SHP   : 6f 3D Control Tower (GTDROP+GTHPAD), Radar Unit, Twin Cylindrical Fuel Tanks & GTHPAD pad shoulder
  - GTAIRSMK.SHP : 34f buildup animation (17 build + 17 shadow)
  - GTAIRS_A.SHP : 40f rotating radar dish on Radar Unit + blinking beacon on Control Tower roof (20 active + 20 empty)
  - GTAIRS_B.SHP : 80f pulsing runway shoulder/threshold/hazard lights (20 normal, 20 damaged, 40 empty)
  - GSTRICON.SHP : 1f 64x48 CAMEO.PAL sidebar cameo
"""

import glob
import math
import os
import sys

from PIL import Image, ImageDraw

_THIS_DIR = os.path.dirname(os.path.abspath(__file__))
_MOD_TOOLS = os.path.normpath(os.path.join(_THIS_DIR, ".."))
sys.path.insert(0, os.path.join(_MOD_TOOLS, "batch11"))
sys.path.insert(0, os.path.normpath(os.path.join(_MOD_TOOLS, "..", "snapshots", "pre-buildanim2", "tools")))

import mixread  # noqa: E402
from tslib import read_shp, write_shp  # noqa: E402

STOCK_DIR = r"C:\Westwood\SUN"
PCACHE_DIR = r"C:\Westwood\SUN-dev\game-src\PCACHE"
SCRATCH_DIR = r"C:\Westwood\SUN-dist\_build\scratch-htol-art"

W, H = 288, 200
OX, OY = 144, 100

IDX_SHADOW = 1

# Neutral greys (32=white .. 63=black)
WHITE_BRIGHT = 34   # #eeeeee
WHITE_LINE = 37     # #d2d2d2
WHITE_SOFT = 40     # #bababa
STEEL_HI = 41       # #b2b2b2
STEEL_LITE = 43     # #a1a1a1
STEEL_MID = 46      # #898989
STEEL_DIM = 49      # #717171
STEEL_DARK = 52     # #555555
ASPHALT_HI = 54     # #444444
ASPHALT_MID = 55    # #3c3c3c
ASPHALT_LO = 56     # #343434
ASPHALT_DK = 57     # #2c2c2c
SKID_DARK = 58      # #242424
PIT_BLACK = 60      # #141414

# Olive-tan concrete (identical in UNITTEM & UNITSNO)
CONC_HI = 65        # #c6c6ae
CONC_LIT = 67       # #aeae95
CONC_MID = 69       # #95957d
CONC_SHAD = 71      # #7d7d65
CONC_DARK = 73      # #65654c
CONC_SEAM = 75      # #4c4c34

# Steel-blue / glass / GTDROP cornice trim (80..95)
BLUE_HI = 82        # #c6c6de
BLUE_TRIM = 85      # #a1a1ba
BLUE_GLASS_HI = 89  # #717189
BLUE_GLASS = 92     # #4c4c65
BLUE_GLASS_DK = 95  # #282840

# GDI tan-gold armor (128..143)
TAN_HI = 128        # #d6be79
TAN_LIT = 130       # #c6ae71
TAN_MID = 133       # #a59561
TAN_SHAD = 136      # #8d7950
TAN_DARK = 139      # #71613c
TAN_DEEP = 162      # #342c20

# Warm yellow / warning markings (176..187)
YEL_HI = 179        # #ffe265
YEL_LINE = 183      # #f6b650
YEL_DK = 185        # #e69530
WARN_ORG = 186      # #d67910

# House-color remap ramp (16..31)
REMAP_BRT = 18
REMAP_HI = 20
REMAP_MID = 22
REMAP_SHAD = 25
REMAP_DK = 28

# Indicator lights
LIT_WHITE = 240
LIT_GREEN = 245
LIT_YELLOW = 246
LIT_AMBER = 247
LIT_ORANGE = 248
LIT_RED = 249
LIT_RED_DK = 250


def load_stock_assets(names):
    """Read-only lookup: checks scratch cache first, then stock MIX archives (skipping audio/movie MIXes)."""
    wanted = {n.upper(): mixread.tsid(n) for n in names}
    found = {}
    for n in list(wanted):
        cached = os.path.join(SCRATCH_DIR, n)
        if os.path.isfile(cached):
            found[n] = open(cached, "rb").read()
    if len(found) == len(wanted):
        return found

    priority = [
        "expand01.mix",
        "patch.mix",
        "TIBSUN.MIX",
        "CONQUER.MIX",
        "TEMPERAT.MIX",
        "CACHE.MIX",
        "LOCAL.MIX",
        "sidec01.mix",
        "sidec02.mix",
    ]
    all_mixes = [os.path.join(STOCK_DIR, m) for m in priority if os.path.isfile(os.path.join(STOCK_DIR, m))]
    seen = set(os.path.normcase(p) for p in all_mixes)
    for p in sorted(glob.glob(os.path.join(STOCK_DIR, "*.mix")) + glob.glob(os.path.join(STOCK_DIR, "*.MIX"))):
        base = os.path.basename(p).upper()
        if any(base.startswith(x) for x in ("MOVIE", "SCORE", "SPEECH", "SOUND", "MAP", "AUD")):
            continue
        if os.path.normcase(p) not in seen and os.path.getsize(p) < 250 * 1024 * 1024:
            all_mixes.append(p)
            seen.add(os.path.normcase(p))

    sub_ids = [mixread.tsid(s) for s in (
        "LOCAL.MIX", "CACHE.MIX", "CONQUER.MIX", "TEMPERAT.MIX", "ISOTEMP.MIX",
        "ECACHE01.MIX", "ELOCAL01.MIX", "ECACHE02.MIX", "ELOCAL02.MIX", "EXPAND01.MIX",
        "SIDEC01.MIX", "SIDEC02.MIX",
    )]

    def scan(ents):
        for n, tid in wanted.items():
            if n not in found and tid in ents:
                found[n] = ents[tid]

    for mp in all_mixes:
        if len(found) == len(wanted):
            break
        try:
            ents = mixread.parse(open(mp, "rb").read())
        except Exception:
            continue
        scan(ents)
        for sid in sub_ids:
            if len(found) == len(wanted):
                break
            if sid in ents:
                try:
                    scan(mixread.parse(ents[sid]))
                except Exception:
                    pass
    missing = set(wanted) - set(found)
    if missing:
        raise RuntimeError(f"Missing stock assets from {STOCK_DIR}: {sorted(missing)}")
    return found


def pal_from_bytes(d):
    return [(d[i * 3] * 255 // 63, d[i * 3 + 1] * 255 // 63, d[i * 3 + 2] * 255 // 63) for i in range(256)]


def iso_to_px(cx, cy, cz=0.0):
    return (OX + (cx - cy) * 24.0, OY + (cx + cy) * 12.0 - cz)


def px_to_iso(px, py, cz=0.0):
    u = (px - OX) / 24.0
    v = (py + cz - OY) / 12.0
    return (0.5 * (u + v), 0.5 * (v - u))


def h_hash(x, y, seed=0):
    n = (x * 374761393 + y * 668265263 + seed * 1442695041) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFF) / 255.0


def new_grid(w=W, h=H):
    return [[0] * w for _ in range(h)]


def clone_grid(g):
    return [row[:] for row in g]


def set_px(g, x, y, v):
    if v and 0 <= x < len(g[0]) and 0 <= y < len(g):
        g[y][x] = v


def frame_to_canvas(f, w, h):
    c = [[0] * w for _ in range(h)]
    for yy in range(f["h"]):
        for xx in range(f["w"]):
            v = f["pix"][yy * f["w"] + xx]
            if v:
                X, Y = f["x"] + xx, f["y"] + yy
                if 0 <= X < w and 0 <= Y < h:
                    c[Y][X] = v
    return c


def avg_color(grid, pal):
    rs = gs = bs = n = 0
    for row in grid:
        for v in row:
            if v and v != IDX_SHADOW:
                r, g, b = pal[v]
                rs += r; gs += g; bs += b; n += 1
    if n == 0:
        return (0, 0, 0, 0)
    return (rs // n, gs // n, bs // n, 0)


def crop_to_shp_frame(grid, pal, flags=3):
    h = len(grid)
    w = len(grid[0]) if h else 0
    xs = []
    ys = []
    for y in range(h):
        for x in range(w):
            if grid[y][x]:
                xs.append(x)
                ys.append(y)
    if not xs:
        return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray())
    x0, x1 = min(xs), max(xs)
    y0, y1 = min(ys), max(ys)
    fw, fh = x1 - x0 + 1, y1 - y0 + 1
    pix = bytearray(fw * fh)
    for y in range(y0, y1 + 1):
        row = grid[y]
        off = (y - y0) * fw
        for x in range(x0, x1 + 1):
            pix[off + (x - x0)] = row[x]
    return dict(x=x0, y=y0, w=fw, h=fh, flags=flags, color=avg_color(grid, pal), res=0, pix=pix)


def draw_iso_box(g, zbuf, cx0, cy0, cx1, cy1, cz0, cz1, top_fn, right_fn, front_fn):
    """Painter-style depth-buffered isometric 3D box (Y+=SW front face, X+=SE right face)."""
    def put(px, py, depth, v):
        if v and 0 <= px < W and 0 <= py < H and depth >= zbuf[py][px]:
            zbuf[py][px] = depth
            g[py][px] = v

    # Top face (cz = cz1)
    if top_fn is not None:
        pts = [iso_to_px(a, b, cz1) for a, b in ((cx0, cy0), (cx1, cy0), (cx1, cy1), (cx0, cy1))]
        x0 = max(0, int(math.floor(min(p[0] for p in pts))) - 1)
        x1 = min(W - 1, int(math.ceil(max(p[0] for p in pts))) + 1)
        y0 = max(0, int(math.floor(min(p[1] for p in pts))) - 1)
        y1 = min(H - 1, int(math.ceil(max(p[1] for p in pts))) + 1)
        for py in range(y0, y1 + 1):
            for px in range(x0, x1 + 1):
                cx, cy = px_to_iso(px + 0.5, py + 0.5, cz1)
                if cx0 <= cx <= cx1 and cy0 <= cy <= cy1:
                    v = top_fn(cx, cy, px, py)
                    if v:
                        put(px, py, cx + cy + cz1 * 0.02 + 0.04, v)

    # Front-Left face (cy = cy1, facing SW toward strip/camera)
    if front_fn is not None:
        steps_x = max(2, int((cx1 - cx0) * 44))
        steps_z = max(2, int((cz1 - cz0) * 2.2))
        for ix in range(steps_x + 1):
            cx = cx0 + (cx1 - cx0) * (ix / steps_x)
            for iz in range(steps_z + 1):
                cz = cz0 + (cz1 - cz0) * (iz / steps_z)
                fpx, fpy = iso_to_px(cx, cy1, cz)
                v = front_fn(cx, cy1, cz, (cx - cx0) / max(1e-6, cx1 - cx0), (cz - cz0) / max(1e-6, cz1 - cz0))
                if v:
                    put(int(round(fpx)), int(round(fpy)), cx + cy1 + cz * 0.02, v)

    # Front-Right face (cx = cx1, facing SE)
    if right_fn is not None:
        steps_y = max(2, int((cy1 - cy0) * 44))
        steps_z = max(2, int((cz1 - cz0) * 2.2))
        for iy in range(steps_y + 1):
            cy = cy0 + (cy1 - cy0) * (iy / steps_y)
            for iz in range(steps_z + 1):
                cz = cz0 + (cz1 - cz0) * (iz / steps_z)
                fpx, fpy = iso_to_px(cx1, cy, cz)
                v = right_fn(cx1, cy, cz, (cy - cy0) / max(1e-6, cy1 - cy0), (cz - cz0) / max(1e-6, cz1 - cz0))
                if v:
                    put(int(round(fpx)), int(round(fpy)), cx1 + cy + cz * 0.02, v)


# Crisp 4x6 bitmap glyphs for runway threshold number '23' (readable from SE approach)
GLYPH_2 = [
    "1111",
    "0001",
    "1111",
    "1000",
    "1000",
    "1111",
]
GLYPH_3 = [
    "1111",
    "0001",
    "0111",
    "0001",
    "0001",
    "1111",
]


def sample_23_marking(cx, cy):
    """Test whether (cx, cy) falls inside crisp runway number '23' near SE threshold."""
    if not (3.16 <= cx <= 3.42 and 1.66 <= cy <= 2.34):
        return False
    row = int((cx - 3.16) / (3.42 - 3.16) * 6.0)
    row = max(0, min(5, row))
    if 2.04 <= cy <= 2.32:
        col = int((2.32 - cy) / 0.28 * 4.0)
        col = max(0, min(3, col))
        return GLYPH_2[row][col] == "1"
    if 1.68 <= cy <= 1.96:
        col = int((1.96 - cy) / 0.28 * 4.0)
        col = max(0, min(3, col))
        return GLYPH_3[row][col] == "1"
    return False


def build_bib(pal, gthpadbb_frames):
    """Build GTAIRSBB.SHP (6f): GTHPAD-grafted NW circular turnaround pad + hazard band + segmented asphalt runway."""
    # Runway shoulder light positions (cx, cy, kind)
    light_coords = [
        # 5 pairs along runway + hazard transition edges
        (1.76, 1.13, "amber"),
        (1.76, 2.87, "amber"),
        (2.30, 1.13, "amber"),
        (2.30, 2.87, "amber"),
        (2.85, 1.13, "amber"),
        (2.85, 2.87, "amber"),
        (3.40, 1.13, "amber"),
        (3.40, 2.87, "amber"),
        (3.90, 1.16, "green"),
        (3.90, 2.84, "green"),
        # Perimeter blue/amber taxi lights around NW circular turnaround pad
        (0.28, 1.50, "amber"),
        (0.28, 2.50, "amber"),
    ]

    # Graft offset for GTHPADBB (96x96, center (48,48)=(0,0)) onto (0..2, 1..3) of 288x200:
    # (0,1) on 4x3 is (144-24, 100+12) = (120, 112) => dx = 120-48 = +72, dy = 112-48 = +64.
    GTH_DX, GTH_DY = 72, 64

    def paint_bib(state):
        g = new_grid()
        gth_c = frame_to_canvas(gthpadbb_frames[state], 96, 96)

        # 1. Lay down grafted GTHPADBB base around NW turnaround area (cx <= 1.80, cy >= 1.00)
        #    Note: preserve concrete outer skirt & beveled concrete edge from stock GTHPADBB!
        for sy in range(96):
            for sx in range(96):
                v = gth_c[sy][sx]
                if not v:
                    continue
                tx, ty = sx + GTH_DX, sy + GTH_DY
                if not (0 <= tx < W and 0 <= ty < H):
                    continue
                cx, cy = px_to_iso(tx + 0.5, ty + 0.5, 0.0)
                if cx <= 1.72 and cx >= 0.06 and cy >= 1.04 and cy <= 2.94:
                    # Drop dark outer strut overhang pixels from GTHPADBB outside bevel skirt
                    if v in (1, 58, 59, 60, 61, 62, 63) and (cx < 0.25 or cy > 2.86):
                        continue
                    # Unify pinkish clay foundation indices (96..111) into concrete bevel tones matching runway curbs
                    if 96 <= v <= 102:
                        v = CONC_MID
                    elif 103 <= v <= 111:
                        v = CONC_DARK
                    g[ty][tx] = v

        # 2. Paint full 4x3 concrete aprons, NW circular GDI pad medallion, hazard stripes & segmented asphalt strip
        for py in range(H):
            for px in range(W):
                cx, cy = px_to_iso(px + 0.5, py + 0.5, 0.0)
                rng = h_hash(px, py, 17)

                # Evaluate distance from NW turnaround pad center (1.0, 2.0)
                dx_pad = cx - 1.0
                dy_pad = cy - 2.0
                r_pad = math.hypot(dx_pad, dy_pad)

                # Check if inside the Y=0 support facilities apron (cx in [0.10..3.88], cy in [0.08..1.10])
                in_top_apron = (0.12 <= cx <= 3.86) and (0.08 <= cy <= 1.12)
                # Chamfer corners cleanly on Y=0 apron
                if (cx - 0.12) + (cy - 0.08) < 0.22:
                    in_top_apron = False
                if (3.86 - cx) + (cy - 0.08) < 0.16:
                    in_top_apron = False

                # Check if inside the main horizontal runway + rounded NW apron (cy in [1.06..2.94], cx in [0.10..3.94])
                in_strip_apron = (1.06 <= cy <= 2.94) and (
                    (cx >= 1.00 and cx <= 3.94) or (r_pad <= 0.96 and cx >= 0.04)
                )

                # Damage craters for state 1 & 2
                crater = 0.0
                if state >= 1:
                    craters = [(2.55, 1.92, 0.42), (3.32, 2.22, 0.36), (1.42, 1.58, 0.28)]
                    if state == 2:
                        craters += [(2.00, 2.10, 0.52), (0.85, 2.05, 0.55), (3.55, 1.70, 0.46), (2.95, 0.72, 0.50)]
                    for ccx, ccy, cr in craters:
                        d = math.hypot(cx - ccx, cy - ccy)
                        wobble = 0.06 * math.sin(px * 0.8 + py * 0.6)
                        if d < cr + wobble:
                            crater = max(crater, 1.0 - d / (cr + 0.04))

                if crater > 0.58:
                    g[py][px] = PIT_BLACK if crater > 0.80 else (SKID_DARK if rng < 0.6 else CONC_SEAM)
                    continue
                elif crater > 0.28:
                    g[py][px] = CONC_SEAM if rng < 0.5 else CONC_DARK
                    continue

                # Outer dirt/snow feathered edge around the runway apron
                if not in_top_apron and not in_strip_apron:
                    if 1.00 <= cy <= 3.00 and 1.70 <= cx <= 3.98 and not g[py][px]:
                        edge_d = max(1.06 - cy, cy - 2.94, cx - 3.94)
                        if 0.0 <= edge_d < 0.055 and rng > edge_d * 14.0:
                            g[py][px] = 216 if cy > 2.9 else 230
                    continue

                # Support apron along Y=0 (under Control Tower, Radar Shack & Twin Fuel Tanks)
                if in_top_apron and cy < 1.06:
                    c_col = CONC_MID if rng < 0.62 else (CONC_LIT if rng < 0.85 else CONC_SHAD)
                    if cy < 0.14 or cx < 0.22:
                        c_col = CONC_HI if rng < 0.65 else CONC_LIT
                    elif cx > 3.78:
                        c_col = CONC_DARK
                    # Slab joints every 1 cell
                    if abs((cx * 1.0) - round(cx * 1.0)) < 0.03 or abs(cy - 0.58) < 0.025:
                        c_col = CONC_SHAD
                    # Subtle oil stains under fuel tanks (cx=2.5..3.7)
                    if 2.55 <= cx <= 3.70 and 0.45 <= cy <= 0.96 and rng < 0.18:
                        c_col = CONC_DARK
                    g[py][px] = c_col
                    continue

                # NW Circular Turnaround Pad Medallion (inspired by GTHPADBB + Tiberian Dawn Airstrip!)
                if r_pad <= 0.78 and cx <= 1.72:
                    if r_pad >= 0.70:
                        # Outer crisp white circle ring
                        g[py][px] = WHITE_BRIGHT if rng < 0.75 else WHITE_LINE
                    elif r_pad >= 0.62:
                        # Dark recess collar groove separating ring from inner disc
                        g[py][px] = ASPHALT_DK
                    else:
                        # House-color GDI circular disc with bold white forward-East delta pointer!
                        # Delta arrow pointing +X (DIR_E): centered at (1.0, 2.0), base at dx=-0.34, tip at dx=+0.38
                        in_delta = False
                        if -0.32 <= dx_pad <= 0.36:
                            frac = (0.36 - dx_pad) / 0.68  # 0 at tip, 1 at base
                            half_w = frac * 0.36
                            if abs(dy_pad) <= half_w:
                                # Slight inward V-notch on arrow tail (matches classic airstrip triangle!)
                                tail_notch = -0.32 + 0.14 * (1.0 - min(1.0, abs(dy_pad) / 0.36))
                                if dx_pad >= tail_notch:
                                    in_delta = True
                        if in_delta:
                            col = WHITE_BRIGHT if rng < 0.78 else WHITE_LINE
                            if abs(dy_pad) > half_w - 0.04 and dx_pad < 0.32:
                                col = STEEL_LITE
                        else:
                            # Textured GDI house-color ramp (18..24) with slight panel radial shading
                            if state == 1 and crater > 0.1:
                                col = REMAP_DK
                            elif dx_pad + dy_pad < -0.1:
                                col = REMAP_HI if rng < 0.65 else REMAP_MID
                            else:
                                col = REMAP_MID if rng < 0.65 else REMAP_SHAD
                        g[py][px] = col
                    continue

                # Runway Corridor (cx in [1.72..3.94], cy in [1.18..2.82])
                if cx >= 1.72 and 1.18 <= cy <= 2.82:
                    # 1) Bold diagonal GDI house-color / charcoal hazard stripe band (cx 1.72..2.02)
                    if cx <= 2.04:
                        if cx <= 1.76 or cx >= 2.00:
                            g[py][px] = WHITE_LINE
                        else:
                            stripe = int(math.floor((cx * 5.2 + cy * 3.8))) % 2
                            if stripe == 0:
                                g[py][px] = REMAP_HI if rng < 0.65 else REMAP_MID
                            else:
                                g[py][px] = ASPHALT_DK if rng < 0.7 else SKID_DARK
                        continue

                    # 2) SE Concrete Threshold Apron & Piano Keys & '23' (cx 3.48..3.94)
                    if cx >= 3.48:
                        base = CONC_MID if rng < 0.6 else (CONC_LIT if rng < 0.85 else CONC_SHAD)
                        if cx >= 3.88:
                            base = CONC_DARK  # ramp drop lip at SE edge
                        # Piano-key white bars at cx 3.55..3.85
                        if 3.55 <= cx <= 3.85:
                            for y0, y1 in ((1.26, 1.38), (1.44, 1.56), (1.62, 1.74), (1.80, 1.92),
                                           (2.08, 2.20), (2.26, 2.38), (2.44, 2.56), (2.62, 2.74)):
                                if y0 <= cy <= y1:
                                    base = WHITE_BRIGHT if rng < 0.75 else WHITE_LINE
                        g[py][px] = base
                        continue

                    # 3) Main Segmented Dark Asphalt Strip (cx 2.04..3.48)
                    base = ASPHALT_MID if rng < 0.50 else (ASPHALT_LO if rng < 0.86 else ASPHALT_HI)
                    # Heavy landing tire skid streaks down center tracks (cy=1.84, 2.16)
                    for track_y in (1.84, 2.16):
                        if abs(cy - track_y) < 0.08 and rng < (0.48 if cx > 2.8 else 0.25):
                            base = ASPHALT_DK if abs(cy - track_y) > 0.04 else SKID_DARK

                    # Interlocking notched concrete expansion joints (matching reference screenshot!)
                    for sx_seam in (2.52, 3.00):
                        # Notched step in middle around cy=1.7..2.3
                        seam_x = sx_seam + (0.08 if 1.68 <= cy <= 2.32 else 0.0)
                        if abs(cx - seam_x) < 0.024 or (abs(cx - (sx_seam + 0.04)) < 0.04 and (abs(cy - 1.68) < 0.022 or abs(cy - 2.32) < 0.022)):
                            base = STEEL_LITE if cx < seam_x else ASPHALT_DK

                    # Crisp white runway side boundary lines (cy ~ 1.24 and 2.76)
                    if 1.21 <= cy <= 1.255 or 2.745 <= cy <= 2.79:
                        base = WHITE_LINE if rng < 0.75 else WHITE_SOFT

                    # Crisp dashed white centerline along cy=2.00 (cx 2.12..3.12)
                    if 1.96 <= cy <= 2.04 and 2.12 <= cx <= 3.10:
                        if ((cx - 2.12) % 0.42) < 0.24:
                            base = WHITE_BRIGHT if rng < 0.75 else WHITE_LINE

                    # '23' runway number right before SE threshold!
                    if sample_23_marking(cx, cy):
                        base = WHITE_BRIGHT

                    if state == 1 and crater > 0.08:
                        base = SKID_DARK
                    g[py][px] = base
                    continue

                # Outer raised concrete runway shoulders (cy 1.06..1.18 and 2.82..2.94) & NW surround
                if in_strip_apron:
                    # Keep GTHPADBB's beveled concrete curb texture around NW circle if already drawn & unscarred
                    if cx < 1.55 and r_pad > 0.78 and g[py][px] and state == 0:
                        continue
                    c_col = CONC_MID if rng < 0.6 else (CONC_LIT if rng < 0.85 else CONC_SHAD)
                    if cy < 1.11:
                        c_col = CONC_HI if rng < 0.6 else CONC_LIT
                    elif cy > 2.89 or cx > 3.89:
                        c_col = CONC_DARK if rng < 0.65 else CONC_SEAM
                    # Shoulder expansion seams every 0.5 cell along cx
                    if abs((cx * 2.0) - round(cx * 2.0)) < 0.025 and cx > 1.7:
                        c_col = CONC_SHAD
                    g[py][px] = c_col

        # Paint recessed steel runway light housings
        for lx, ly, lkind in light_coords:
            lpx, lpy = iso_to_px(lx, ly, 0.0)
            ilx, ily = int(round(lpx)), int(round(lpy))
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    v = PIT_BLACK if (dx == 0 and dy == 0) else STEEL_DARK
                    set_px(g, ilx + dx, ily + dy, v)

        return g

    frames = [crop_to_shp_frame(paint_bib(st), pal, flags=3) for st in (0, 1, 2)]
    for _ in range(3):
        frames.append(dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray()))
    return frames, light_coords


def extract_gtdrop_wing(gtdrop_frame):
    """Extract GTDROP's iconic GDI winged shield face cleanly without stray border slivers (192x144 canvas)."""
    src = frame_to_canvas(gtdrop_frame, 192, 144)
    out = [[0] * 192 for _ in range(144)]
    for y in range(60, 96):
        for x in range(47, 79):
            v = src[y][x]
            if not v:
                continue
            # Exclude lone antenna spike at x>=73, y<68, stray white edge halo at left rim, and pit corner
            if x >= 73 and y < 68:
                continue
            if y > 83 + (x - 47) * 0.42:
                continue
            # Strip bright cream halo slivers on the outer left edge of the cropped wing
            if x <= 49 and v in (32, 33, 34, 35, 80, 81, 82, 128):
                continue
            out[y][x] = v
    return out


def extract_gthpad_shoulder(gthpad_frame):
    """Extract GTHPAD's NW corner shoulder tanks, trimming out raw black overhang shadows & upper booth."""
    src = frame_to_canvas(gthpad_frame, 96, 96)
    out = [[0] * 96 for _ in range(96)]
    for y in range(40, 72):
        for x in range(14, 42):
            v = src[y][x]
            if not v:
                continue
            # Drop black outer drop-shadow silhouette & pinkish base pixels from stock GTHPAD margin
            if v in (1, 58, 59, 60, 61, 62, 63) and x < 24 and y > 56:
                continue
            if 96 <= v <= 111:
                v = CONC_MID if v <= 102 else CONC_DARK
            out[y][x] = v
    return out


def draw_cylindrical_tank(g, zb, cx0, cx1, cy_mid, r_cell, cz_base, state, seed):
    """Draw a horizontal brushed-steel/tan fuel tank running along +X (NW->SE) on concrete cradles."""
    def put(px, py, depth, v):
        if v and 0 <= px < W and 0 <= py < H and depth >= zb[py][px]:
            zb[py][px] = depth
            g[py][px] = v

    # Concrete saddle cradles at cx0+0.18 and cx1-0.18
    if state < 2:
        for sx in (cx0 + 0.14, cx1 - 0.24):
            draw_iso_box(
                g, zb, sx, cy_mid - r_cell * 0.9, sx + 0.12, cy_mid + r_cell * 0.9, 0, cz_base + 2,
                lambda cx, cy, px, py: CONC_MID,
                lambda cx, cy, cz, u, v: CONC_DARK,
                lambda cx, cy, cz, u, v: CONC_SHAD,
            )

    steps_x = 56
    steps_theta = 40
    r_px = r_cell * 20.0  # cylinder visual vertical/radial scale in pixels
    for ix in range(steps_x + 1):
        u_x = ix / steps_x
        cx = cx0 + (cx1 - cx0) * u_x
        for it in range(steps_theta + 1):
            # Visible arc from -0.25pi (back-top) to +1.05pi (front-bottom) around cylinder axis
            theta = -0.30 * math.pi + 1.32 * math.pi * (it / steps_theta)
            sin_t = math.sin(theta)
            cos_t = math.cos(theta)
            # Crushed/ruptured center dip in state 1, collapsed shards in state 2
            crush = 1.0
            if state == 1 and seed == 0 and 0.28 < u_x < 0.72:
                # Torn burnt gash on rear tank just like reference damaged screenshot!
                gash = 1.0 - abs(u_x - 0.50) / 0.22
                if sin_t > -0.1 and gash > 0.25:
                    continue
                crush = 0.78
            elif state == 2:
                if u_x > 0.48:
                    continue
                crush = 0.55

            cy = cy_mid + sin_t * r_cell
            cz = cz_base + (r_cell * 11.5) * crush + cos_t * (r_px * 0.55) * crush
            fpx, fpy = iso_to_px(cx, cy, cz)
            px, py = int(round(fpx)), int(round(fpy))
            rng = h_hash(px, py, 61 + seed)

            # Shading from top-left bright highlight down to underside shadow
            lit = cos_t * 0.75 - sin_t * 0.45
            if state == 1 and (seed == 0 or 0.35 < u_x < 0.65) and rng < 0.38:
                col = SKID_DARK if rng < 0.2 else CONC_SEAM
            elif state == 2:
                col = SKID_DARK if rng < 0.5 else STEEL_DARK
            elif 0.43 <= u_x <= 0.52 or u_x < 0.05 or u_x > 0.95:
                # GDI house-color tank band + end seam ribs
                if u_x < 0.05 or u_x > 0.95:
                    col = STEEL_DARK if lit < 0 else STEEL_MID
                else:
                    col = REMAP_HI if lit > 0.25 else (REMAP_MID if lit > -0.2 else REMAP_DK)
            else:
                if lit > 0.55:
                    col = WHITE_SOFT if rng < 0.5 else CONC_HI
                elif lit > 0.20:
                    col = STEEL_HI if rng < 0.6 else CONC_LIT
                elif lit > -0.15:
                    col = STEEL_MID if rng < 0.65 else TAN_LIT
                elif lit > -0.45:
                    col = STEEL_DIM
                else:
                    col = STEEL_DARK
            put(px, py, cx + cy + cz * 0.02, col)

        # Draw solid circular SE front end-cap of cylinder (cx = cx1)
        if state < 2 and ix == steps_x:
            for ir in range(1, 21):
                r_frac = ir / 20.0
                for it2 in range(48):
                    ang = (it2 / 48.0) * 2.0 * math.pi
                    cy_c = cy_mid + math.sin(ang) * r_cell * r_frac
                    cz_c = cz_base + (r_cell * 11.5) + math.cos(ang) * (r_px * 0.55) * r_frac
                    epx, epy = iso_to_px(cx1, cy_c, cz_c)
                    col = STEEL_DARK if r_frac > 0.85 else (STEEL_DIM if (r_frac > 0.45 or math.sin(ang) > 0) else STEEL_MID)
                    put(int(round(epx)), int(round(epy)), cx1 + cy_c + cz_c * 0.02 + 0.03, col)


def draw_3d_structure(pal, gtdrop_frames, gthpad_frames, state=0):
    """Build frame 0/1/2 of GTAIRS.SHP: GTHPAD shoulder + GTDROP/GTHPAD Control Tower + Radar Shack + Twin Fuel Tanks."""
    g = new_grid()
    zb = [[-1e9] * W for _ in range(H)]

    def put(px, py, depth, v):
        if v and 0 <= px < W and 0 <= py < H and depth >= zb[py][px]:
            zb[py][px] = depth
            g[py][px] = v

    # 1. Graft GTHPAD's NW shoulder tanks onto a clean beveled concrete retaining skirt (cx=0.06..0.52, cy=1.08..2.22)
    if state < 2:
        draw_iso_box(
            g, zb, 0.14, 1.12, 0.56, 2.24, 0, 5,
            lambda cx, cy, px, py: CONC_MID if h_hash(px, py, 12) < 0.6 else CONC_LIT,
            lambda cx, cy, cz, u, v: CONC_DARK,
            lambda cx, cy, cz, u, v: CONC_HI if v > 0.75 else CONC_SHAD,
        )
    pad_sh = extract_gthpad_shoulder(gthpad_frames[state])
    GTH_DX, GTH_DY = 72, 64
    for sy in range(96):
        for sx in range(96):
            v = pad_sh[sy][sx]
            if not v:
                continue
            tx, ty = sx + GTH_DX, sy + GTH_DY
            if not (0 <= tx < W and 0 <= ty < H):
                continue
            cx, cy = px_to_iso(tx + 0.5, ty + 0.5, 0.0)
            if (cy > 2.34 and cx > 0.30) or cx < 0.04 or cy < 0.92:
                continue
            put(tx, ty, 2.2 + cx + cy * 0.5, v)

    # Low concrete pad bumper + 3 tiny GDI status vents on SW rim matching uploaded_media_0 bottom-left detail!
    if state < 2:
        for vx in (0.58, 0.76, 0.94):
            draw_iso_box(
                g, zb, vx, 2.86, vx + 0.11, 2.97, 0, 4,
                lambda cx, cy, px, py: REMAP_HI,
                lambda cx, cy, cz, u, v: STEEL_DARK,
                lambda cx, cy, cz, u, v: STEEL_MID if v > 0.4 else REMAP_SHAD,
            )

    # 2. NE CONTROL TOWER (cx=0.20..1.18, cy=0.14..0.98, Y=0, X=0..1)
    #    Westwood-textured armored bunker + GTDROP winged shield + paneled tower shaft + panoramic ATC cab + mast!
    if state < 2:
        # Base armored concrete annex + chamfered plinth (cz=0..14)
        def base_top(cx, cy, px, py):
            rng = h_hash(px, py, 21)
            if cx < 0.30 or cy < 0.22:
                return BLUE_TRIM if rng < 0.7 else STEEL_HI
            return CONC_LIT if rng < 0.65 else CONC_MID

        def base_right(cx, cy, cz, u, v):
            rng = h_hash(int(cy * 20), int(cz * 2), 22)
            if v < 0.18:
                return CONC_DARK
            if int(u * 4) % 2 == 0 and u > 0.15 and u < 0.85:
                return TAN_DARK if rng < 0.4 else TAN_SHAD
            return TAN_SHAD if rng < 0.7 else CONC_SHAD

        def base_front(cx, cy, cz, u, v):
            if 0.35 < u < 0.65 and v < 0.65:
                return PIT_BLACK if v < 0.55 else STEEL_DARK
            rng = h_hash(int(cx * 20), int(cz * 2), 23)
            if v > 0.85:
                return CONC_HI
            return TAN_MID if rng < 0.65 else TAN_LIT

        draw_iso_box(g, zb, 0.20, 0.14, 1.18, 0.98, 0, 13, base_top, base_right, base_front)

        # Graft GTDROP's iconic GDI Winged Command Shield cleanly seated on the lower tower podium
        wing = extract_gtdrop_wing(gtdrop_frames[state])
        for sy in range(144):
            for sx in range(192):
                v = wing[sy][sx]
                if not v:
                    continue
                tx, ty = sx + 74, sy + 32
                cx, cy = px_to_iso(tx + 0.5, ty + 0.5, 0.0)
                if 0.20 <= cx <= 1.24:
                    put(tx, ty, 3.6 + cx + cy * 0.3, v)

        # Ribbed/paneled ATC neck shaft (cz=13..25)
        def shaft_right(cx, cy, cz, u, v):
            if u < 0.12 or u > 0.88:
                return CONC_DARK
            if v > 0.86 or v < 0.14:
                return STEEL_DARK
            return TAN_DARK if (int(v * 6) % 2 == 0 or int(u * 6) % 2 == 0) else TAN_SHAD

        def shaft_front(cx, cy, cz, u, v):
            if u < 0.12 or u > 0.88:
                return STEEL_MID
            if v < 0.14:
                return CONC_DARK
            if 0.38 < u < 0.62 and 0.22 < v < 0.78:
                return STEEL_DARK  # Recessed elevator louver panel
            return TAN_LIT if h_hash(int(cx * 18), int(cz * 2), 29) < 0.6 else TAN_MID

        draw_iso_box(
            g, zb, 0.36, 0.22, 0.94, 0.82, 13, 25,
            lambda cx, cy, px, py: STEEL_DARK,
            shaft_right,
            shaft_front,
        )

        # Panoramic ATC Observation Cab (cz=25..34) with dark corner mullions & amber console glow
        def cab_right(cx, cy, cz, u, v):
            if v > 0.82:
                return STEEL_DARK  # Roof eaves shadow lip
            if v < 0.18:
                return TAN_SHAD
            if u < 0.12 or u > 0.88 or abs(u - 0.5) < 0.07:
                return STEEL_DARK
            return BLUE_GLASS_DK if v > 0.52 else (YEL_LINE if v < 0.38 and 0.22 < u < 0.76 else BLUE_GLASS)

        def cab_front(cx, cy, cz, u, v):
            if v > 0.82:
                return STEEL_DARK  # Deep roof overhang shadow line
            if v < 0.18:
                return TAN_LIT
            if u < 0.11 or u > 0.89 or abs(u - 0.5) < 0.07:
                return STEEL_DARK
            if 0.22 <= v <= 0.42 and (0.18 < u < 0.42 or 0.58 < u < 0.82):
                return YEL_HI if state == 0 else CONC_DARK
            return BLUE_GLASS_HI if v > 0.58 else BLUE_GLASS

        draw_iso_box(
            g, zb, 0.28, 0.16, 1.00, 0.88, 25, 34,
            lambda cx, cy, px, py: BLUE_TRIM,
            cab_right,
            cab_front,
        )

        # Multi-layered Westwood ATC Roof Cap with parapet rim, recessed slate roof & HVAC box (cz=34..39)
        def roof_top(cx, cy, px, py):
            rng = h_hash(px, py, 33)
            # Outer GDI house-color parapet trim & corner armor plates
            edge_x = min(cx - 0.22, 1.04 - cx)
            edge_y = min(cy - 0.12, 0.92 - cy)
            if edge_x < 0.11 or edge_y < 0.11:
                if edge_x + edge_y < 0.24:
                    return CONC_HI if cx + cy < 1.1 else CONC_LIT
                return REMAP_HI if cx + cy < 1.1 else REMAP_MID
            # Recessed gravel/slate roof deck
            return STEEL_DARK if rng < 0.45 else STEEL_DIM

        draw_iso_box(
            g, zb, 0.22, 0.12, 1.04, 0.92, 34, 39,
            roof_top,
            lambda cx, cy, cz, u, v: (CONC_DARK if v < 0.28 else (REMAP_DK if v < 0.70 else REMAP_SHAD)),
            lambda cx, cy, cz, u, v: (CONC_LIT if v > 0.82 else (REMAP_SHAD if v < 0.35 else REMAP_BRT)),
        )
        # Rooftop comms HVAC box + stepped beacon mast base (cz=39..43)
        draw_iso_box(
            g, zb, 0.36, 0.46, 0.64, 0.74, 39, 43,
            lambda cx, cy, px, py: CONC_HI if h_hash(px, py, 37) < 0.6 else STEEL_HI,
            lambda cx, cy, cz, u, v: STEEL_DARK,
            lambda cx, cy, cz, u, v: STEEL_MID if u < 0.6 else STEEL_DIM,
        )
        # Tall tapered comms lattice mast + whip antennas
        for mx, my, mh, thick in ((0.54, 0.30, 13, True), (0.86, 0.24, 10, False)):
            px0, py0 = iso_to_px(mx, my, 39)
            ipx, ipy = int(round(px0)), int(round(py0))
            for k in range(mh):
                col = WHITE_SOFT if k > mh - 3 else (STEEL_HI if k % 2 == 0 else STEEL_DARK)
                put(ipx, ipy - k, 15.0, col)
                if thick and k < 6:
                    put(ipx - 1, ipy - k, 15.0, STEEL_DARK)
                    put(ipx + 1, ipy - k, 15.0, STEEL_DIM)
    else:
        for bx0, by0, bx1, by1, bh in (
            (0.24, 0.18, 0.72, 0.78, 9),
            (0.68, 0.26, 1.10, 0.88, 5),
            (0.36, 0.24, 0.64, 0.56, 14),
        ):
            draw_iso_box(
                g, zb, bx0, by0, bx1, by1, 0, bh,
                lambda cx, cy, px, py: PIT_BLACK if h_hash(px, py, 3) < 0.45 else (CONC_SEAM if (px + py) % 2 else TAN_DEEP),
                lambda cx, cy, cz, u, v: TAN_DEEP if h_hash(int(cy * 12), int(cz), 5) < 0.7 else SKID_DARK,
                lambda cx, cy, cz, u, v: (REMAP_DK if v > 0.65 and u < 0.6 else CONC_SEAM) if h_hash(int(cx * 12), int(cz), 9) < 0.75 else PIT_BLACK,
            )

    # Connecting utility conduit walkway between Control Tower & Radar Bunker (cx=1.18..1.48)
    draw_iso_box(
        g, zb, 1.16, 0.28, 1.48, 0.74, 0, 5 if state < 2 else 2,
        lambda cx, cy, px, py: STEEL_MID if abs(cy - 0.50) < 0.08 else (CONC_MID if h_hash(px, py, 8) < 0.6 else CONC_LIT),
        lambda cx, cy, cz, u, v: CONC_DARK,
        lambda cx, cy, cz, u, v: CONC_SHAD if v < 0.7 else CONC_HI,
    )

    # 3. NE RADAR / COMMS BUNKER (cx=1.44..2.28, cy=0.14..0.92, cz=0..18) — Westwood GDI style!
    if state < 2:
        # Chamfered armored concrete plinth base (cz=0..4)
        draw_iso_box(
            g, zb, 1.42, 0.12, 2.30, 0.94, 0, 4,
            lambda cx, cy, px, py: CONC_HI if (cx < 1.50 or cy < 0.20) else CONC_LIT,
            lambda cx, cy, cz, u, v: CONC_DARK,
            lambda cx, cy, cz, u, v: CONC_MID if v < 0.6 else CONC_HI,
        )
        # Main ribbed & dithered armored comms bunker (cz=4..14)
        h_rad = 14 if state == 0 else 11

        def rad_top(cx, cy, px, py):
            rng = h_hash(px, py, 41)
            # Crisp concrete coping + recessed dark steel decking
            if min(cx - 1.48, 2.22 - cx) < 0.10 or min(cy - 0.18, 0.86 - cy) < 0.10:
                return CONC_HI if (cx + cy) < 2.2 else CONC_LIT
            return STEEL_DIM if rng < 0.55 else (STEEL_DARK if rng < 0.85 else CONC_SHAD)

        def rad_right(cx, cy, cz, u, v):
            rng = h_hash(int(cy * 22), int(cz * 2), 42)
            if v > 0.88:
                return CONC_LIT
            if 0.68 <= v <= 0.85:
                return REMAP_DK if rng < 0.4 else REMAP_SHAD
            if u < 0.10 or u > 0.90:
                return CONC_DARK
            # Vertical armor ribs + dark louver vents
            if 0.25 <= u <= 0.75 and 0.20 <= v <= 0.52:
                return PIT_BLACK if int(v * 14) % 2 == 0 else STEEL_DARK
            return TAN_DARK if int(u * 8) % 2 == 0 else (TAN_SHAD if rng < 0.7 else CONC_DARK)

        def rad_front(cx, cy, cz, u, v):
            rng = h_hash(int(cx * 22), int(cz * 2), 43)
            if v > 0.88:
                return CONC_HI
            if 0.68 <= v <= 0.85:
                return REMAP_HI if rng < 0.65 else REMAP_MID
            if u < 0.08 or u > 0.92:
                return CONC_SHAD
            # Armored recessed service bay door (left) & vertical cooling louvers (right)
            if 0.16 <= u <= 0.44 and 0.05 <= v <= 0.56:
                if u < 0.20 or u > 0.40 or v > 0.50:
                    return STEEL_DARK
                return PIT_BLACK if abs(u - 0.30) < 0.02 else STEEL_DIM
            if 0.54 <= u <= 0.82 and 0.20 <= v <= 0.54:
                return STEEL_DARK if int(v * 16) % 2 == 0 else STEEL_MID
            return TAN_LIT if (int(u * 10) % 2 == 0 and rng < 0.6) else TAN_MID

        draw_iso_box(g, zb, 1.48, 0.18, 2.22, 0.86, 4, h_rad, rad_top, rad_right, rad_front)

        # Raised octagonal steel turntable pedestal for rotating radar dish (cz=14..18)
        draw_iso_box(
            g, zb, 1.70, 0.36, 2.02, 0.68, h_rad, h_rad + 4,
            lambda cx, cy, px, py: PIT_BLACK if math.hypot(cx - 1.86, cy - 0.52) < 0.09 else STEEL_MID,
            lambda cx, cy, cz, u, v: STEEL_DARK,
            lambda cx, cy, cz, u, v: STEEL_HI if v > 0.6 else STEEL_DIM,
        )
    else:
        for rx0, rx1, rbh in ((1.52, 1.94, 7), (1.88, 2.24, 4)):
            draw_iso_box(
                g, zb, rx0, 0.18, rx1, 0.86, 0, rbh,
                lambda cx, cy, px, py: PIT_BLACK if h_hash(px, py, 44) < 0.5 else CONC_SEAM,
                lambda cx, cy, cz, u, v: TAN_DEEP,
                lambda cx, cy, cz, u, v: SKID_DARK if v > 0.5 else REMAP_DK,
            )

    # 4. TWIN CYLINDRICAL AVIATION FUEL TANKS (cx=2.48..3.76, cy=0.14..0.94, X=2..3, Y=0)
    #    Rear tank at cy=0.34, Front tank at cy=0.72
    draw_cylindrical_tank(g, zb, 2.50, 3.68, 0.34, r_cell=0.18, cz_base=1.5, state=state, seed=0)
    draw_cylindrical_tank(g, zb, 2.46, 3.74, 0.74, r_cell=0.18, cz_base=1.5, state=state, seed=1)

    # Damage soot overlay on intact surfaces
    if state == 1:
        for py in range(H):
            for px in range(W):
                if g[py][px] and h_hash(px, py, 88) < 0.12:
                    cx, cy = px_to_iso(px + 0.5, py + 0.5, 0.0)
                    if cy < 1.1 or (1.3 < cx < 2.2):
                        g[py][px] = PIT_BLACK if (px + py) % 2 == 0 else TAN_DEEP

    return g


def project_shadow_from_3d(solid_grid):
    """Generate clean TS index-1 ground shadow silhouette cast East-SE."""
    shad = new_grid()
    for y in range(H):
        for x in range(W):
            if not solid_grid[y][x]:
                continue
            cx, cy = px_to_iso(x + 0.5, y + 0.5, 0.0)
            # Only cast elevated shadow from objects (Control Tower, Radar, Fuel Tanks)
            if cy <= 1.2 or cx <= 0.6:
                _, gy = iso_to_px(max(0.1, min(3.9, cx)), max(0.1, min(2.9, cy)), 0.0)
                elev = max(0, gy - y)
                if elev > 4 and ((x > 0 and solid_grid[y][x - 1]) or (x + 1 < W and solid_grid[y][x + 1])):  # skip 1px whip antenna specks
                    sx = x + int(round(elev * 0.42)) + 2
                    sy = y + int(round(elev * 0.16)) + 2
                    if 0 <= sx < W and 0 <= sy < H and not solid_grid[sy][sx]:
                        shad[sy][sx] = IDX_SHADOW
    out = clone_grid(shad)
    for y in range(1, H - 1):
        for x in range(1, W - 1):
            if not shad[y][x] and not solid_grid[y][x]:
                nbrs = (shad[y][x - 1] > 0) + (shad[y][x + 1] > 0) + (shad[y - 1][x] > 0) + (shad[y + 1][x] > 0)
                if nbrs >= 3:
                    out[y][x] = IDX_SHADOW
    return out


def build_building_frames(pal, gtdrop_frames, gthpad_frames):
    f0 = draw_3d_structure(pal, gtdrop_frames, gthpad_frames, state=0)
    f1 = draw_3d_structure(pal, gtdrop_frames, gthpad_frames, state=1)
    f2 = draw_3d_structure(pal, gtdrop_frames, gthpad_frames, state=2)
    s0 = project_shadow_from_3d(f0)
    s1 = project_shadow_from_3d(f1)
    s2 = project_shadow_from_3d(f2)
    frames = [crop_to_shp_frame(gr, pal, flags=3) for gr in (f0, f1, f2, s0, s1, s2)]
    return frames, f0, f1, f2


def build_radar_anim(pal, gtdrop_a_frames):
    """Build GTAIRS_A.SHP (40f): 360-deg rotating parabolic radar dish on Radar Bunker + Control Tower mast beacon."""
    # Pedestal top center at (1.86, 0.52, 18.0) -> (176, 111)
    rad_px, rad_py = iso_to_px(1.86, 0.52, 18.0)
    rx = int(round(rad_px))
    ry = int(round(rad_py))
    # Mast beacon tip at (0.54, 0.30, 52.0)
    beacon_px, beacon_py = iso_to_px(0.54, 0.30, 52.0)
    bx, by = int(round(beacon_px)), int(round(beacon_py))
    frames = []
    for i in range(20):
        g = new_grid()
        theta = (i / 20.0) * 2.0 * math.pi
        dir_x = math.cos(theta)
        dir_y = math.sin(theta)
        # Render crisp 3D rotating parabolic radar dish centered at (rx, ry - 4)
        zb_d = [[-1e9] * W for _ in range(H)]
        def put_d(px, py, depth, v):
            if v and 0 <= px < W and 0 <= py < H and depth >= zb_d[py][px]:
                zb_d[py][px] = depth
                g[py][px] = v

        # Central rotor hub column (ry-3..ry)
        for dy in range(-3, 2):
            put_d(rx - 1, ry + dy, 0.0, STEEL_MID)
            put_d(rx, ry + dy, 0.0, STEEL_HI if dy < 0 else STEEL_DIM)
            put_d(rx + 1, ry + dy, 0.0, STEEL_DARK)

        # Parabolic reflector dish face spanning u in [-7..+7], v in [-5..+5] rotated by theta
        for iv in range(-12, 13):
            v_lat = iv / 2.4   # -5..+5 vertical curve
            for iu in range(-16, 17):
                u_lat = iu / 2.2  # -7.2..+7.2 horizontal dish span
                if (u_lat / 7.2) ** 2 + (v_lat / 5.2) ** 2 > 1.0:
                    continue
                curve = 0.08 * (u_lat * u_lat + v_lat * v_lat) - 1.5
                # Project dish point onto screen (isometric foreshortening)
                wx = u_lat * (-dir_y) + curve * dir_x
                wy = (u_lat * dir_x + curve * dir_y) * 0.55 - v_lat
                spx = int(round(rx + wx))
                spy = int(round(ry - 6 + wy))
                depth = 1.0 + u_lat * dir_x + curve * dir_y
                edge = (u_lat / 7.2) ** 2 + (v_lat / 5.2) ** 2 > 0.78
                front_facing = (dir_y > -0.25)
                if edge:
                    col = REMAP_HI if dir_x < 0.2 else STEEL_DARK
                elif front_facing:
                    col = STEEL_HI if (v_lat > 1.2 or ((iu + iv) & 1 == 0 and v_lat > -1.0)) else (STEEL_MID if v_lat > -2.0 else STEEL_DIM)
                else:
                    col = TAN_MID if v_lat > 0 else TAN_DARK
                put_d(spx, spy, depth, col)

        # Feed horn mast jutting forward from dish bowl along (dir_x, dir_y)
        for t_s in range(1, 7):
            hx = int(round(rx + dir_x * t_s * 0.9))
            hy = int(round(ry - 6 + dir_y * t_s * 0.5))
            put_d(hx, hy, 5.0 + dir_y * t_s, WHITE_LINE if t_s >= 5 else STEEL_DARK)

        # Control Tower mast aviation warning beacon (pulses red/amber)
        if (i // 5) % 2 == 0:
            set_px(g, bx, by, LIT_RED)
            set_px(g, bx, by - 1, LIT_AMBER if i % 10 < 2 else LIT_RED)
        else:
            set_px(g, bx, by, LIT_RED_DK)
        frames.append(crop_to_shp_frame(g, pal, flags=3))
    for _ in range(20):
        frames.append(dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray()))
    return frames


def build_runway_lights_anim(pal, light_coords):
    """Build GTAIRS_B.SHP (80f): pulsing runway shoulder chase lights (0..19 normal, 20..39 damaged, 40..79 empty)."""
    frames = []
    # Pair edge lights along +X from NW hazard -> SE threshold (pairs 0..3) + SE green pair (4) + NW pad pair (5)
    for i in range(20):
        g = new_grid()
        chase = (i // 3) % 5
        for idx, (cx, cy, kind) in enumerate(light_coords):
            px, py = iso_to_px(cx, cy, 0.0)
            ix, iy = int(round(px)), int(round(py))
            pair = idx // 2
            if kind == "green":
                on = (i % 10) < 8
                set_px(g, ix, iy, LIT_GREEN if on else 170)
                if on and i % 10 < 3:
                    set_px(g, ix + 1, iy, LIT_GREEN)
            else:
                bright = (pair == chase) or ((pair + 1) % 5 == chase and i % 3 == 0)
                col = LIT_YELLOW if bright else (LIT_AMBER if (i % 8) < 5 else STEEL_MID)
                set_px(g, ix, iy, col)
                if bright:
                    set_px(g, ix + 1, iy, LIT_AMBER)
        frames.append(crop_to_shp_frame(g, pal, flags=3))

    for i in range(20):
        g = new_grid()
        for idx, (cx, cy, kind) in enumerate(light_coords):
            if idx in (2, 5, 7, 9):
                continue
            px, py = iso_to_px(cx, cy, 0.0)
            ix, iy = int(round(px)), int(round(py))
            fl = h_hash(idx, i, 73)
            if fl < 0.35:
                set_px(g, ix, iy, LIT_WHITE if fl < 0.1 else LIT_ORANGE)
            elif fl < 0.65:
                set_px(g, ix, iy, WARN_ORG)
        frames.append(crop_to_shp_frame(g, pal, flags=3))

    for _ in range(40):
        frames.append(dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray()))
    return frames


def build_buildup(pal, bib_f0, tower_f0, tower_shad0):
    """Build GTAIRSMK.SHP (34 frames: 17 progressive buildup + 17 shadow)."""
    bib_g = frame_to_canvas(bib_f0, W, H)
    frames = []
    shadows = []

    for step in range(17):
        g = new_grid()
        sh = new_grid()
        t = step / 16.0
        rad = 0.5 + t * 3.2
        for py in range(H):
            for px in range(W):
                bv = bib_g[py][px]
                if not bv:
                    continue
                cx, cy = px_to_iso(px + 0.5, py + 0.5, 0.0)
                d = max(abs(cx - 2.0) * 0.9, abs(cy - 1.5) * 1.15)
                if d <= rad:
                    if step < 4:
                        g[py][px] = CONC_MID if ((px + py) % 2 == 0) else CONC_SHAD
                    elif step < 8:
                        g[py][px] = ASPHALT_LO if bv in (WHITE_BRIGHT, WHITE_LINE, WHITE_SOFT) else (TAN_SHAD if 16 <= bv <= 31 else bv)
                    else:
                        g[py][px] = bv
        if step >= 6:
            rise = min(1.0, (step - 5) / 10.0)
            for py in range(H):
                for px in range(W):
                    tv = tower_f0[py][px]
                    if not tv:
                        continue
                    cx, cy = px_to_iso(px + 0.5, py + 0.5, 0.0)
                    _, gy = iso_to_px(max(0.1, min(3.8, cx)), max(0.1, min(2.8, cy)), 0.0)
                    cur_top = gy - rise * max(0.0, gy - py + 2.0)
                    if step >= 15 or py >= cur_top:
                        if step < 10:
                            g[py][px] = STEEL_DIM if ((px ^ py) & 1) else STEEL_MID
                        elif step < 14:
                            g[py][px] = TAN_SHAD if 16 <= tv <= 31 else tv
                        else:
                            g[py][px] = tv
            for py in range(H):
                for px in range(W):
                    if tower_shad0[py][px] and rise > 0.45:
                        sh[py][px] = IDX_SHADOW

        frames.append(crop_to_shp_frame(g, pal, flags=3))
        shadows.append(crop_to_shp_frame(sh, pal, flags=3))

    return frames + shadows


def build_cameo(pal, cameopal, bib_f0, tower_f0, rad_f0=None):
    """Build 64x48 GSTRICON.SHP in CAMEO.PAL from the combination Airstrip art + 2x preview PNG."""
    bib_g = frame_to_canvas(bib_f0, W, H)
    rad_g = frame_to_canvas(rad_f0, W, H) if rad_f0 and rad_f0["w"] > 0 else None
    full = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    fpx = full.load()
    gdi_gold = [
        (255, 232, 82), (246, 218, 72), (234, 202, 64), (222, 188, 56),
        (210, 174, 48), (198, 160, 44), (186, 146, 40), (174, 134, 36),
        (160, 122, 32), (146, 110, 28), (132, 98, 24), (118, 86, 20),
        (104, 74, 16), (88, 62, 12), (72, 50, 8), (56, 38, 6),
    ]
    for y in range(H):
        for x in range(W):
            v = (rad_g[y][x] if rad_g and rad_g[y][x] else 0) or (tower_f0[y][x] if tower_f0[y][x] else bib_g[y][x])
            if v:
                if 16 <= v <= 31:
                    r, g, b = gdi_gold[v - 16]
                else:
                    r, g, b = pal[v]
                fpx[x, y] = (r, g, b, 255)

    # Tightly frame whole 4x3 runway + tower + twin tanks with room above tower mast: x=68..244, y=54..186
    crop = full.crop((68, 54, 244, 186))
    icon = Image.new("RGB", (64, 48), (18, 16, 12))
    dr = ImageDraw.Draw(icon)
    for y in range(48):
        for x in range(64):
            n = h_hash(x, y, 505)
            if y < 10:
                c = int(76 + n * 42)
                icon.putpixel((x, y), (c, c + 2, c + 4))
            elif y < 19:
                c = int(14 + n * 24)
                icon.putpixel((x, y), (c + 2, c + 2, c))
            else:
                r = int(52 + n * 38)
                g = int(42 + n * 28)
                b = int(20 + n * 16)
                icon.putpixel((x, y), (r, g, b))

    scaled = crop.resize((60, 42), Image.Resampling.BILINEAR)
    icon.paste(scaled, (2, 3), scaled)
    dr.rectangle([0, 0, 63, 47], outline=(24, 24, 22))
    dr.line([(1, 1), (62, 1)], fill=(70, 70, 66))
    dr.line([(1, 1), (1, 46)], fill=(70, 70, 66))

    pix = bytearray(64 * 48)
    for y in range(48):
        for x in range(64):
            r, g, b = icon.getpixel((x, y))
            best_i = 1
            best_d = 1e12
            for ci in range(1, 256):
                cr, cg, cb = cameopal[ci]
                d = (r - cr) * (r - cr) + (g - cg) * (g - cg) + (b - cb) * (b - cb)
                if d < best_d:
                    best_d = d
                    best_i = ci
            pix[y * 64 + x] = best_i

    prev = Image.new("RGB", (64, 48))
    for y in range(48):
        for x in range(64):
            prev.putpixel((x, y), cameopal[pix[y * 64 + x]])
    prev.resize((128, 96), Image.Resampling.NEAREST).save(os.path.join(SCRATCH_DIR, "GSTRICON_2x.png"))

    return [dict(x=0, y=0, w=64, h=48, flags=1, color=(105, 92, 68, 0), res=0, pix=pix)]


def render_previews(pal, bib_fr, bld_fr, mk_fr, rad_fr, lgt_fr):
    os.makedirs(SCRATCH_DIR, exist_ok=True)
    gdi_gold = [
        (255, 232, 82), (246, 218, 72), (234, 202, 64), (222, 188, 56),
        (210, 174, 48), (198, 160, 44), (186, 146, 40), (174, 134, 36),
        (160, 122, 32), (146, 110, 28), (132, 98, 24), (118, 86, 20),
        (104, 74, 16), (88, 62, 12), (72, 50, 8), (56, 38, 6),
    ]

    def paint_layers(im, layers, remap_gold=True):
        px = im.load()
        for fr in layers:
            if not fr or fr["w"] == 0:
                continue
            for yy in range(fr["h"]):
                for xx in range(fr["w"]):
                    v = fr["pix"][yy * fr["w"] + xx]
                    if not v:
                        continue
                    X, Y = fr["x"] + xx, fr["y"] + yy
                    if not (0 <= X < W and 0 <= Y < H):
                        continue
                    if v == IDX_SHADOW:
                        r0, g0, b0, _ = px[X, Y]
                        px[X, Y] = (r0 // 2, g0 // 2, b0 // 2, 255)
                    elif remap_gold and 16 <= v <= 31:
                        px[X, Y] = gdi_gold[v - 16] + (255,)
                    else:
                        px[X, Y] = pal[v] + (255,)

    # 1. Composite intact + 4x3 diamond grid + Dock/Threshold markers
    comp = Image.new("RGBA", (W, H), (62, 82, 56, 255))
    paint_layers(comp, [bld_fr[3], bib_fr[0], bld_fr[0], rad_fr[0], lgt_fr[0]], remap_gold=True)
    comp3 = comp.resize((W * 3, H * 3), Image.Resampling.NEAREST)
    dr = ImageDraw.Draw(comp3)
    for gx in range(5):
        p0 = iso_to_px(gx, 0)
        p1 = iso_to_px(gx, 3)
        dr.line([(p0[0] * 3, p0[1] * 3), (p1[0] * 3, p1[1] * 3)], fill=(0, 255, 255, 110), width=1)
    for gy in range(4):
        p0 = iso_to_px(0, gy)
        p1 = iso_to_px(4, gy)
        dr.line([(p0[0] * 3, p0[1] * 3), (p1[0] * 3, p1[1] * 3)], fill=(255, 255, 0, 110), width=1)
    for cx, cy, col, lbl in ((1.0, 2.0, (255, 0, 255), "DOCK"), (3.5, 2.0, (0, 255, 0), "THRESH/EXIT")):
        px, py = iso_to_px(cx, cy)
        sx, sy = int(round(px * 3)), int(round(py * 3))
        dr.ellipse([sx - 6, sy - 6, sx + 6, sy + 6], outline=col, width=2)
        dr.text((sx + 8, sy - 5), lbl, fill=col)
    comp3.save(os.path.join(SCRATCH_DIR, "preview_GAAIRS_composite.png"))

    # 2. States sheet
    sheet = Image.new("RGBA", (W * 2 + 6, H * 2 + 28), (38, 42, 48, 255))
    sdr = ImageDraw.Draw(sheet)
    specs = [
        (0, 0, "Intact (GDI Gold Remap)", [bld_fr[3], bib_fr[0], bld_fr[0], rad_fr[0], lgt_fr[0]], True),
        (1, 0, "Intact (Raw Remap Indices)", [bld_fr[3], bib_fr[0], bld_fr[0]], False),
        (0, 1, "Damaged", [bld_fr[4], bib_fr[1], bld_fr[1], lgt_fr[20]], True),
        (1, 1, "Rubble", [bld_fr[5], bib_fr[2], bld_fr[2]], True),
    ]
    for col_i, row_i, title, lay, gold in specs:
        im = Image.new("RGBA", (W, H), (62, 82, 56, 255))
        paint_layers(im, lay, remap_gold=gold)
        ox_s = col_i * (W + 4) + 2
        oy_s = row_i * (H + 14) + 2
        sheet.paste(im, (ox_s, oy_s))
        sdr.text((ox_s + 4, oy_s + H + 1), title, fill=(230, 230, 160, 255))
    sheet.resize((sheet.width * 2, sheet.height * 2), Image.Resampling.NEAREST).save(
        os.path.join(SCRATCH_DIR, "preview_GAAIRS_states.png")
    )

    # 3. Buildup strip sheet
    mk_cols, mk_rows = 6, 4
    mk_im = Image.new("RGBA", (mk_cols * (W // 2 + 2), mk_rows * (H // 2 + 12)), (40, 44, 52, 255))
    mdr = ImageDraw.Draw(mk_im)
    show_mk = list(range(17)) + [24, 28, 30, 32, 33]
    for idx, fi in enumerate(show_mk):
        tile = Image.new("RGBA", (W, H), (62, 82, 56, 255))
        paint_layers(tile, [mk_fr[fi]], remap_gold=True)
        half = tile.resize((W // 2, H // 2), Image.Resampling.NEAREST)
        tx = (idx % mk_cols) * (W // 2 + 2) + 1
        ty = (idx // mk_cols) * (H // 2 + 12) + 1
        mk_im.paste(half, (tx, ty))
        mdr.text((tx, ty + H // 2 + 1), f"mk {fi}", fill=(220, 220, 140, 255))
    mk_im.save(os.path.join(SCRATCH_DIR, "preview_GTAIRSMK.png"))


def main():
    assets = load_stock_assets(["GTDROP.SHP", "GTDROP_A.SHP", "GTHPAD.SHP", "GTHPADBB.SHP", "UNITTEM.PAL", "CAMEO.PAL"])
    pal = pal_from_bytes(assets["UNITTEM.PAL"])
    cameopal = pal_from_bytes(assets["CAMEO.PAL"])
    _, _, gtdrop_frames = read_shp(assets["GTDROP.SHP"])
    _, _, gtdrop_a_frames = read_shp(assets["GTDROP_A.SHP"])
    _, _, gthpad_frames = read_shp(assets["GTHPAD.SHP"])
    _, _, gthpadbb_frames = read_shp(assets["GTHPADBB.SHP"])

    os.makedirs(PCACHE_DIR, exist_ok=True)
    os.makedirs(SCRATCH_DIR, exist_ok=True)

    bib_fr, light_coords = build_bib(pal, gthpadbb_frames)
    bld_fr, f0, f1, f2 = build_building_frames(pal, gtdrop_frames, gthpad_frames)
    rad_fr = build_radar_anim(pal, gtdrop_a_frames)
    lgt_fr = build_runway_lights_anim(pal, light_coords)
    mk_fr = build_buildup(pal, bib_fr[0], f0, frame_to_canvas(bld_fr[3], W, H))
    cameo_fr = build_cameo(pal, cameopal, bib_fr[0], f0, rad_fr[0])

    write_shp(os.path.join(PCACHE_DIR, "GTAIRSBB.SHP"), W, H, bib_fr)
    write_shp(os.path.join(PCACHE_DIR, "GTAIRS.SHP"), W, H, bld_fr)
    write_shp(os.path.join(PCACHE_DIR, "GTAIRS_A.SHP"), W, H, rad_fr)
    write_shp(os.path.join(PCACHE_DIR, "GTAIRS_B.SHP"), W, H, lgt_fr)
    write_shp(os.path.join(PCACHE_DIR, "GTAIRSMK.SHP"), W, H, mk_fr)
    write_shp(os.path.join(PCACHE_DIR, "GSTRICON.SHP"), 64, 48, cameo_fr)

    render_previews(pal, bib_fr, bld_fr, mk_fr, rad_fr, lgt_fr)
    print(f"Wrote 6 SHPs to {PCACHE_DIR} and previews to {SCRATCH_DIR}")


if __name__ == "__main__":
    main()
