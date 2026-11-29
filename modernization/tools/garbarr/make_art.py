"""make_art.py: builds GARBARR.SHP, the garrison window barricades, from Westwood pixels only.

Every pixel is copied from the game's own art (unit palette indices):
  * sheet-metal plate  - the concrete slab of the GDI wall (GTWALL.SHP frame 10), lit face for
                         the left (south-west) wall, shaded face for the right (south-east) wall,
                         sheared to the iso wall angle;
  * sandbags           - the sandbag wall (GTSAND.SHP): frame 10 (E-W run) for the left wall,
                         frame 5 (N-S run) for the right wall; damaged = frames 26 / 21;
  * occupant           - the helmet of the light infantry (E1.SHP) seen through the firing slit;
  * house colour       - plate pixels recoloured onto the remap ramp (16-31) by brightness,
                         a painted stripe on manned plates.
Frame = variant*12 + face*4 + damaged*2 + manned  (face 0 = left/SW wall, 1 = right/SE wall, 2 = face-on wall).
Canvas 24x24; the slot's wall-base point sits at canvas (12,16).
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
from common import *

SW, SH = 24, 24
AX, AY = 12, 16
PW = 12            # plate width (columns)
PH = 10            # plate height (rows above the wall base)
BAGW = 7           # bags reach +-7 columns
BAGH = 5           # bag rows

unit = load_pal(RAW + 'UNITTEM.PAL')
_, _, sand = read_shp(RAW + 'GTSAND.SHP')
_, _, wall = read_shp(RAW + 'GTWALL.SHP')
_, _, e1 = read_shp(RAW + 'E1.SHP')


def lum(i):
    r, g, b = unit[i]
    return 0.3 * r + 0.59 * g + 0.11 * b


def sat(i):
    r, g, b = unit[i]
    return max(r, g, b) - min(r, g, b)


def pix(f, x, y):
    if 0 <= x < f['w'] and 0 <= y < f['h']:
        return f['pix'][y * f['w'] + x]
    return 0


def best_patch(f, w, h, target):
    """The flattest patch w x h of grey slab pixels whose mean brightness is near target."""
    best = None
    for y in range(f['h'] - h + 1):
        for x in range(f['w'] - w + 1):
            vals = [pix(f, x + u, y + v) for v in range(h) for u in range(w)]
            if any(v == 0 or v in range(16, 32) or sat(v) > 40 for v in vals):
                continue
            ls = [lum(v) for v in vals]
            m = sum(ls) / len(ls)
            var = sum((l - m) ** 2 for l in ls) / len(ls)
            key = -var - 4 * abs(m - target)
            if best is None or key > best[0]:
                best = (key, x, y)
    _, x, y = best
    return [[pix(f, x + u, y + v) for u in range(w)] for v in range(h)]


REMAP = sorted(range(16, 32), key=lum)          # dark .. bright


def to_remap(i, lo, hi, bias=0.0):
    """Recolour palette index i onto the remap ramp, keeping its relative brightness in [lo,hi]."""
    t = (lum(i) - lo) / max(1.0, hi - lo)
    t = min(1.0, max(0.0, 0.25 + 0.7 * t + bias))
    return REMAP[min(15, int(t * 15.99))]


def darker(i, steps=1):
    """Nearest grey/hue match that is darker: walk down the palette by brightness among similar hues."""
    r, g, b = unit[i]
    cands = [j for j in range(1, 256) if j not in range(16, 32) and lum(j) < lum(i) - 8 * steps
             and abs((unit[j][0] - unit[j][2]) - (r - b)) < 30 and abs((unit[j][1] - unit[j][2]) - (g - b)) < 30]
    return max(cands, key=lum) if cands else i


def base_y(face, x):
    """Wall base row at canvas column x (same rounding as the in-game slot line)."""
    if face == 2:
        return AY
    return AY + ((x - AX) // 2 if face == 0 else (AX - x) // 2)


def column_bottom(f, x):
    for y in range(f['h'] - 1, -1, -1):
        if pix(f, x, y):
            return y
    return -1


PLATE = [best_patch(wall[10], PW, PH, 108), best_patch(wall[10], PW, PH, 80), best_patch(wall[10], PW, PH, 94)]
SLIT = min((j for j in range(1, 256) if j not in range(16, 32) and sat(j) < 12), key=lum)   # darkest neutral
E1HEAD = e1[4]


def head_pixels():
    """Top two rows of the E1 helmet, as (dx, row, index) centred on the head."""
    f = E1HEAD
    top = next(y for y in range(f['h']) if any(pix(f, x, y) for x in range(f['w'])))
    out = []
    for r in range(2):
        xs = [x for x in range(f['w']) if pix(f, x, top + r)]
        cx = (min(xs) + max(xs) + 1) // 2 if xs else 0
        for x in xs:
            out.append((x - cx, r, pix(f, x, top + r)))
    return out


HEAD = head_pixels()


def build(variant, face, damaged, manned):
    out = {}
    patch = PLATE[face]
    flat = [v for row in patch for v in row]
    plo, phi = min(lum(v) for v in flat), max(lum(v) for v in flat)
    x0 = AX - PW // 2
    for u in range(PW):
        x = x0 + u
        by = base_y(face, x)
        for v in range(PH):
            src = patch[PH - 1 - v][(u + variant * 5) % PW]
            idx = src
            if v == PH - 1 or u == 0 or u == PW - 1:
                idx = darker(src)                               # plate rim
            if manned and v in (7, 8) and 1 <= u <= PW - 2:
                idx = to_remap(src, plo, phi)                   # painted house-colour stripe
                if damaged and (u + v) % 3 == 0:
                    idx = darker(src)                           # paint scratched off
            if manned and v in (5, 6) and 2 <= u <= PW - 3:
                idx = SLIT                                      # firing slit
            if damaged:
                far = u if face == 1 else (PW - 1 - u)          # torn corner at the far end
                if v >= PH - 4 + far:
                    continue
                if (u, v) in ((3, 8), (8, 7), (5, 3)):
                    idx = SLIT                                  # bullet holes
            out[(x, by - v)] = idx
    if manned:
        hx = x0 + (PW // 2 if face == 1 else PW // 2 - 1)
        for dx, r, idx in HEAD:
            x = hx + dx
            u = x - x0
            if 2 <= u <= PW - 3:
                out[(x, base_y(face, x) - 6 + r)] = idx
        gun = HEAD[0][2]
        gx = hx + (-2 if face == 1 else 2)
        for k in range(2):
            x = gx + (-k if face == 1 else k)
            out[(x, base_y(face, x) - 5)] = darker(gun)
    # sandbags along the foot of the plate
    f = sand[5 if face == 1 else 10]
    for x in range(AX - BAGW, AX + BAGW + 1):
        sx = f['w'] // 2 + (x - AX) + variant * 4 - 2
        sb = column_bottom(f, sx)
        if sb < 0:
            continue
        st = next(y for y in range(f['h']) if pix(f, sx, y))      # lit top of the bag run
        sb = min(sb, st + BAGH - 1)
        rows = BAGH
        if damaged:
            d = x - AX
            if d in (-1, -2, -3) if face == 1 else d in (1, 2, 3):
                rows = 2                                        # bags blown out of the row
            if abs(d) >= BAGW - 1:
                rows = 0
            elif abs(d) == BAGW - 2:
                rows = 3
        for k in range(rows):
            idx = pix(f, sx, sb - k)
            if idx:
                out[(x, base_y(face, x) + 1 - k)] = idx
    return out


def frames():
    res = []
    for variant in range(2):
        for face in range(3):
            for damaged in range(2):
                for manned in range(2):
                    res.append(build(variant, face, damaged, manned))
    return res


def to_shp_frame(px):
    xs = [x for x, y in px]
    ys = [y for x, y in px]
    x0, y0 = min(xs), min(ys)
    w, h = max(xs) - x0 + 1, max(ys) - y0 + 1
    buf = bytearray(w * h)
    for (x, y), v in px.items():
        buf[(y - y0) * w + (x - x0)] = v
    return dict(x=x0, y=y0, w=w, h=h, flags=3, color=(0, 0, 0, 0), res=0, pix=buf)


if __name__ == '__main__':
    fr = [to_shp_frame(p) for p in frames()]
    for p in fr:
        assert 0 <= p['x'] and p['x'] + p['w'] <= SW and 0 <= p['y'] and p['y'] + p['h'] <= SH, (p['x'], p['y'], p['w'], p['h'])
    for out in (G + 'GARBARR.SHP', (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\garrison_barricades\\GARBARR.SHP')):
        write_shp(out, SW, SH, fr)
    print('frames', len(fr), 'slit', SLIT, 'remap order', REMAP)
