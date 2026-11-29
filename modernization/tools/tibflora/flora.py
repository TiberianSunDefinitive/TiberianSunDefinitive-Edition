"""flora.py: shared code for the Tiberium-mutated tree art (batch 14, reworked in batch 15).

Every TREE01..TREE25 (temperate .TEM and snow .SNO) gets two mutated variants built only from
Westwood pixels:
  stage 1 'TI' (infested, blighted): the tree's own silhouette, recoloured after the Tiberian Sun
      concept art and the blighted-tree references. Foliage withers to grey-brown (thinned at the
      crown edge, sickly yellow-green and rust patches), bark turns the dark red / black ribbed
      look of the Firestorm Tiberium trees, pale cyan-white blisters open on the trunk, small
      glowing Tiberium pods sit on the branches (one bigger crown pod on big trees) and a few
      green frond tips cut from the FONA11-15 art poke out of the crown.
  stage 2 'TC' (Firestorm flora): the tree is replaced by the Firestorm Tiberium flora (FONA01-15)
      that matches it best by silhouette: a tall tree becomes a Tiberium tree (FONA11-15), a
      medium/narrow tree a crystal pod plant (FONA01-05), a bush a ribbed pod (FONA06-10). Clumps
      of several trees become a clump: every further trunk of the clump gets a smaller FONA at
      its own foot. The pixels are FONA's own, matched to the unit palette; FONA's glowing greens
      go onto the remap ramp so they glow in the Riparius green like the field next to them.
      Snow: FONA has temperate art only, so the snow variant is the FONA art recoloured to the
      snow unit palette (cooled, slightly desaturated) with frost on its upward-facing pixels,
      taken from the snow trees' own snow colours. A tree with no matching FONA silhouette (a
      fallen trunk lying on the ground) keeps a restyled crystallized variant of its own art
      (stage 1 pushed further: bare ribbed wood, many pods, frond tips).
  The stage-2 types draw with FONA's YDrawFudge (-12, firestrm.ini); the restyled fallback art is
  shifted down by the same amount in its canvas so one fudge per type fits both theaters.

The mutated types draw like Tiberium does: unit palette (UNITTEM/UNITSNO) through the
Riparius colour scheme (NeonGreen), so glow pixels use the remap ramp 16-31 and come out the
exact Tiberium green in both theaters. Everything else is matched to the unit palette with the
remap ramp excluded. Frame 1 (shadow) is the source art's shadow (composited for clumps).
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
import sys, os, colorsys, collections
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr'))
from common import read_shp, write_shp, load_pal, png, Canvas, text, RAW, BG, G

OUT_SHP = os.environ.get('TIBFLORA_OUT', G)
EXT = {'T': 'TEM', 'A': 'SNO'}
ISO = {'T': load_pal(RAW + 'ISOTEM.PAL'), 'A': load_pal(RAW + 'ISOSNO.PAL')}
UNIT = {'T': load_pal(RAW + 'UNITTEM.PAL'), 'A': load_pal(RAW + 'UNITSNO.PAL')}
NAMES = ['TREE%02d' % i for i in range(1, 26)]
FONAS = ['FONA%02d' % i for i in range(1, 16)]
SUFFIX = {1: 'TI', 2: 'TC'}
REMAP = range(16, 32)
FUDGE = -12            # FONA01-15 YDrawFudge (firestrm.ini); every stage-2 type uses it
# FONA families (by the art): Tiberium trees, crystal pod plants, ribbed pods
FAMILY = {'tree': FONAS[10:15], 'crystal': FONAS[0:5], 'pod': FONAS[5:10]}


def neon(pal):
    """Unit palette with the remap ramp as the NeonGreen (HSV 85,255,255) scheme builds it."""
    p = list(pal)
    ref = max(pal[16]) or 1
    for i in REMAP:
        v = max(pal[i]) / ref
        r, g, b = colorsys.hsv_to_rgb(85 / 255, 1.0, v)
        p[i] = (int(r * 255 + .5), int(g * 255 + .5), int(b * 255 + .5))
    return p


NEON = {k: neon(v) for k, v in UNIT.items()}
_nearest_cache = {}


def nearest(th, rgb):
    key = (th, rgb)
    v = _nearest_cache.get(key)
    if v is None:
        pal = UNIT[th]
        best, bd = 1, 1 << 30
        for i in range(1, 256):
            if 16 <= i < 32:
                continue
            c = pal[i]
            dr, dg, db = c[0] - rgb[0], c[1] - rgb[1], c[2] - rgb[2]
            d = 3 * dr * dr + 4 * dg * dg + 2 * db * db
            if d < bd:
                bd, best = d, i
        _nearest_cache[key] = v = best
    return v


def hsh(x, y, s):
    h = (x * 374761393 + y * 668265263 + s * 2246822519) & 0xffffffff
    h = ((h ^ (h >> 13)) * 1274126177) & 0xffffffff
    return h ^ (h >> 16)


def blob(x, y, s, scale=3):
    """Smooth-ish value noise 0..255 (bilinear over a hashed lattice)."""
    gx, gy = x // scale, y // scale
    fx, fy = (x % scale) / scale, (y % scale) / scale
    v00 = hsh(gx, gy, s) & 255
    v10 = hsh(gx + 1, gy, s) & 255
    v01 = hsh(gx, gy + 1, s) & 255
    v11 = hsh(gx + 1, gy + 1, s) & 255
    a = v00 + (v10 - v00) * fx
    b = v01 + (v11 - v01) * fx
    return a + (b - a) * fy


def glow_index(v):
    """Remap ramp index for a glowing pixel of brightness v (0..1): bright -> 16."""
    return 16 + max(0, min(13, int((1.0 - v) * 15)))


crystal_index = glow_index


def hsv(rgb):
    return colorsys.rgb_to_hsv(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0)


def classify(th, rgb):
    h, s, v = hsv(rgb)
    if th == 'A':
        if v > 0.55 and s < 0.25:
            return 'snow', h, s, v
        if 0.10 <= h <= 0.62 and s >= 0.16 and v > 0.10:
            return 'leaf', h, s, v
        return 'bark', h, s, v
    # temperate: trunks and twigs are grey (low saturation); the canopy is tan/olive/green
    if s >= 0.16 and v > 0.12 and (h <= 0.50 or h >= 0.95):
        return 'leaf', h, s, v
    return 'bark', h, s, v


def mix(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t + .5) for i in range(3))


def hsv_rgb(h, s, v):
    r, g, b = colorsys.hsv_to_rgb(h % 1.0, max(0, min(1, s)), max(0, min(1, v)))
    return (int(r * 255 + .5), int(g * 255 + .5), int(b * 255 + .5))


# ---- shape helpers ---------------------------------------------------------------------------
def frame_grid(f):
    g = {}
    for y in range(f['h']):
        for x in range(f['w']):
            v = f['pix'][y * f['w'] + x]
            if v:
                g[(f['x'] + x, f['y'] + y)] = v
    return g


def grid_frame(grid, like, color=(0, 0, 0, 0)):
    if not grid:
        return dict(x=0, y=0, w=0, h=0, flags=0, color=color, res=0, pix=bytearray())
    xs = [p[0] for p in grid]
    ys = [p[1] for p in grid]
    x0, y0, x1, y1 = min(xs), min(ys), max(xs), max(ys)
    w, h = x1 - x0 + 1, y1 - y0 + 1
    pix = bytearray(w * h)
    for (x, y), idx in grid.items():
        pix[(y - y0) * w + (x - x0)] = idx
    return dict(x=x0, y=y0, w=w, h=h, flags=like.get('flags') or 3, color=color, res=0, pix=pix)


def components(grid, reach=2):
    """Connected parts of a shape (pixels within REACH count as touching), biggest first."""
    left = set(grid)
    out = []
    while left:
        p = left.pop()
        comp, todo = [p], [p]
        while todo:
            cx, cy = todo.pop()
            for dx in range(-reach, reach + 1):
                for dy in range(-reach, reach + 1):
                    q = (cx + dx, cy + dy)
                    if q in left:
                        left.remove(q)
                        comp.append(q)
                        todo.append(q)
        out.append(comp)
    out.sort(key=len, reverse=True)
    return out


def box(pts):
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    return min(xs), min(ys), max(xs), max(ys)


def foot(pts):
    """Foot point of a shape: centre of its lowest two rows."""
    y1 = max(p[1] for p in pts)
    xs = [p[0] for p in pts if p[1] >= y1 - 1]
    return (sum(xs) // len(xs), y1)


# ---- FONA art -------------------------------------------------------------------------------
FONA_ART = {n: read_shp(RAW + n + '.TEM') for n in FONAS}


def fona_dims(n):
    W, H, fr = FONA_ART[n]
    pts = list(frame_grid(fr[0]))
    x0, y0, x1, y1 = box(pts)
    return x1 - x0 + 1, y1 - y0 + 1


def is_glow(rgb):
    h, s, v = hsv(rgb)
    return 0.22 <= h <= 0.42 and s >= 0.5 and v >= 0.30


# snow colours for frosting, from the snow trees' own snow pixels (ISOSNO 48-53, 16/17)
FROST = [ISO['A'][i] for i in (17, 48, 50, 51, 52, 53)]


def fona_pixel(th, rgb):
    """FONA (ISOTEM) colour -> unit palette index for theater TH (glow onto the remap ramp)."""
    if is_glow(rgb):
        return glow_index(min(1.0, hsv(rgb)[2] * 1.05))
    if th == 'A':
        h, s, v = hsv(rgb)
        c = hsv_rgb(h, s * 0.78, min(1.0, v * 1.06 + 0.02))
        rgb = mix(c, (150, 168, 196), 0.16)
    return nearest(th, rgb)


def fona_layer(n, th, ox, oy, seed):
    """FONA N converted for theater TH, offset by (ox, oy): (body grid, shadow grid)."""
    W, H, fr = FONA_ART[n]
    src = frame_grid(fr[0])
    body = {}
    for (x, y), v in src.items():
        rgb = ISO['T'][v]
        idx = fona_pixel(th, rgb)
        if th == 'A' and not is_glow(rgb) and (x, y - 1) not in src:
            # frost settles on upward-facing pixels (two deep on broad tops)
            if blob(x, y, seed + 31, 2) > 70:
                idx = nearest('A', FROST[hsh(x, y, seed) % len(FROST)])
                if (x, y + 1) in src and blob(x, y + 1, seed + 37, 2) > 140 and not is_glow(ISO['T'][src[(x, y + 1)]]):
                    body[(x + ox, y + 1 + oy)] = nearest('A', FROST[(hsh(x, y, seed) >> 4) % len(FROST)])
        if (x + ox, y + oy) not in body:
            body[(x + ox, y + oy)] = idx
    shadow = {(x + ox, y + oy): v for (x, y), v in frame_grid(fr[len(fr) // 2]).items()}
    return body, shadow


# ---- matching trees to FONA --------------------------------------------------------------------
# Clumps whose trees overlap (so they are one connected shape): canvas x ranges of the further
# trees, read off the art. Separate trees (a gap between them) are found automatically.
CLUMPS = {
    ('TREE05', 'T'): [(69, 83)],
    ('TREE02', 'A'): [(67, 80)],
    ('TREE04', 'A'): [(50, 63)],
    ('TREE05', 'A'): [(72, 84), (85, 96)],
    ('TREE06', 'A'): [(50, 59)],
    ('TREE07', 'A'): [(48, 61)],
    ('TREE11', 'A'): [(73, 92)],
    ('TREE15', 'A'): [(85, 97)],
    ('TREE17', 'A'): [(71, 92)],
    ('TREE25', 'A'): [(61, 83), (46, 60)],
}
# Shapes with no Firestorm counterpart (fallen trunks / branches lying on the ground): these keep
# a restyled crystallized variant of their own art.
FALLEN = {('TREE24', 'T'), ('TREE12', 'A')}


def tree_parts(name, th):
    """The trees of a tree type's art: [main points, further tree points...]."""
    W, H, fr = read_shp(RAW + name + '.' + EXT[th])
    grid = frame_grid(fr[0])
    ranges = CLUMPS.get((name, th), [])
    split = [[p for p in grid if lo <= p[0] <= hi] for lo, hi in ranges]
    rest = {p: v for p, v in grid.items() if not any(lo <= p[0] <= hi for lo, hi in ranges)}
    comps = components(rest, 1)
    main = comps[0]
    extra = [c for c in comps[1:] if len(c) >= max(40, len(main) // 8)]
    small = [p for c in comps[1:] if c not in extra for p in c]
    return W, H, fr, grid, [main + small] + extra + split


def family_for(w, h):
    if h >= 47:
        return 'tree'
    if h >= 40:
        return 'crystal'
    return 'pod'


def match_all():
    """Deterministic tree -> FONA choice per theater. Returns {(name, th): plan} where plan is
    None (restyled fallback) or a list of (fona, foot_dx, foot_dy) with the main plant first."""
    plans = {}
    for th in ('T', 'A'):
        used = collections.Counter()
        for n in NAMES:
            W, H, fr, grid, parts = tree_parts(n, th)
            x0, y0, x1, y1 = box(parts[0])
            w, h = x1 - x0 + 1, y1 - y0 + 1
            if (n, th) in FALLEN:
                plans[(n, th)] = None       # lying trunk / fallen branches: no FONA silhouette
                continue
            fam = family_for(w, h)
            best = min(FAMILY[fam], key=lambda f: (abs(fona_dims(f)[1] - h * 1.15) + 0.5 * abs(fona_dims(f)[0] - w)
                                                   + 7 * used[f], f))
            used[best] += 1
            plan = [(best, 0, 0)]
            mf = foot(parts[0])
            for c in parts[1:]:
                cx0, cy0, cx1, cy1 = box(c)
                cw, ch = cx1 - cx0 + 1, cy1 - cy0 + 1
                sub = 'crystal' if ch >= 40 else 'pod'
                pool = [f for f in FAMILY[sub] if fona_dims(f)[1] <= max(26, ch * 1.2)] or FAMILY['pod'][3:]
                pick = min(pool, key=lambda f: (abs(fona_dims(f)[1] - ch * 1.1) + 0.5 * abs(fona_dims(f)[0] - cw) + 5 * used[f], f))
                used[pick] += 1
                cf = foot(c)
                plan.append((pick, cf[0] - mf[0], cf[1] - mf[1]))
            plans[(n, th)] = plan
    return plans


def fona_foot(n):
    W, H, fr = FONA_ART[n]
    return foot(list(frame_grid(fr[0])))


# ---- stage 1: blighted / infested ----------------------------------------------------------------
def tip_stamps():
    """Green frond tips cut from the Tiberium trees FONA11-15 (relative px -> ISOTEM rgb)."""
    out = []
    for n in FONAS[10:15]:
        W, H, fr = FONA_ART[n]
        g = frame_grid(fr[0])
        glow = {p: v for p, v in g.items() if is_glow(ISO['T'][v])}
        for c in components(glow, 1):
            if 3 <= len(c) <= 14:
                x0, y0, x1, y1 = box(c)
                if x1 - x0 < 6 and y1 - y0 < 7:
                    out.append({(x - x0, y - y0): ISO['T'][glow[(x, y)]] for (x, y) in c})
    out.sort(key=lambda s: (len(s), sorted(s)))
    return out


TIPS = tip_stamps()
BLISTER = (196, 238, 232)


def blight(name, th, stage, shift=0):
    """Stage 1 art (and, with stage 2, the restyled fallback). Returns (W, H, frames)."""
    W, H, fr = read_shp(RAW + name + '.' + EXT[th])
    body = fr[0]
    seed = int(name[4:]) * 7 + (0 if th == 'T' else 3) + stage * 101
    iso = ISO[th]
    grid = frame_grid(body)
    hard = stage >= 2
    x0, y0, x1, y1 = box(list(grid))
    hgt = y1 - y0 + 1
    out = {}
    kinds = {}
    for (x, y), v in grid.items():
        kinds[(x, y)] = classify(th, iso[v])
    for (x, y), v in grid.items():
        rgb = iso[v]
        kind, h, s, val = kinds[(x, y)]
        rel = (y - y0) / max(1, hgt - 1)          # 0 crown top .. 1 foot
        if kind == 'leaf':
            exposed = any((x + dx, y + dy) not in grid for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            drop = blob(x, y, seed + 5, 2)
            if (exposed and drop > (150 if hard else 205)) or (hard and drop > 120):
                continue                               # withered foliage falls off
            n1 = blob(x, y, seed + 11, 4)
            n2 = blob(x, y, seed + 17, 3)
            if n2 > (200 if not hard else 160):
                c = hsv_rgb(0.99, 0.55, val * 0.80)     # rust-red rot
            elif n1 > 175 and not hard:
                c = hsv_rgb(0.19, 0.45, val * 1.0 + 0.04)     # sickly yellow-green
            else:
                c = hsv_rgb(0.09, s * 0.35 + 0.08, val * (1.0 if not hard else 0.6) + 0.04)  # withered grey-brown
            out[(x, y)] = nearest(th, c)
        elif kind == 'snow':
            out[(x, y)] = nearest(th, mix(rgb, (186, 206, 176), 0.18 if not hard else 0.30))
        else:
            # ribbed dark red / black bark
            rib = (y * 2 + (x // 3)) % (4 if not hard else 3) == 0
            if rib:
                c = hsv_rgb(0.98, 0.55, 0.05 + val * 0.10)
            else:
                c = hsv_rgb(0.99, 0.70, 0.13 + val * (0.42 if not hard else 0.36))
            out[(x, y)] = nearest(th, c)

    # pale blisters on the trunk / thick bark (bark with bark on both sides)
    bark = sorted(p for p, k in kinds.items() if k[0] == 'bark' and p in out
                  and kinds.get((p[0] - 1, p[1]), ('',))[0] == 'bark' and kinds.get((p[0] + 1, p[1]), ('',))[0] == 'bark')
    bark.sort(key=lambda p: hsh(p[0], p[1], seed + 3))
    want = max(2, len(bark) // (14 if not hard else 8))
    placed = []
    for p in bark:
        if len(placed) >= want:
            break
        if all(abs(p[0] - q[0]) + abs(p[1] - q[1]) >= 3 for q in placed):
            placed.append(p)
            out[p] = nearest(th, BLISTER)
            below = (p[0], p[1] + 1)
            if below in out and kinds.get(below, ('',))[0] == 'bark':
                out[below] = nearest(th, mix(BLISTER, (90, 120, 110), 0.45))

    # glowing pods on branches and in the crown (recoloured pixels inside the silhouette)
    cand = [p for p in out if (p[1] - y0) < hgt * 0.7]
    cand.sort(key=lambda p: hsh(p[0], p[1], seed + 7))
    npods = (2 + len(grid) // 450) if not hard else (4 + len(grid) // 220)
    pods = []
    for p in cand:
        if len(pods) >= npods:
            break
        if all(abs(p[0] - q[0]) + abs(p[1] - q[1]) >= 6 for q in pods):
            pods.append(p)
            for (dx, dy), lv in (((0, 0), 1.0), ((1, 0), 0.75), ((0, 1), 0.7), ((1, 1), 0.5)):
                q = (p[0] + dx, p[1] + dy)
                if q in out:
                    out[q] = glow_index(lv)
    # one big crown pod on big trees (the blighted tree's glowing crown)
    if hgt >= 42 or hard:
        top = [p for p in out if p[1] - y0 < hgt * 0.4]
        if top:
            cx = sum(p[0] for p in top) // len(top)
            cy = sum(p[1] for p in top) // len(top)
            for dy in range(-2, 3):
                for dx in range(-2, 3):
                    d = abs(dx) + abs(dy)
                    q = (cx + dx, cy + dy)
                    if d <= 3 and q in grid:
                        out[q] = glow_index(1.0 - d * 0.18)

    # FONA frond tips on the crown edge
    edge = [p for p in out if (p[0], p[1] - 1) not in out and (p[1] - y0) < hgt * 0.6]
    edge.sort(key=lambda p: hsh(p[0], p[1], seed + 9))
    ntips = (2 + seed % 3) if not hard else (6 + seed % 4)
    picks = []
    for p in edge:
        if all(abs(p[0] - q[0]) + abs(p[1] - q[1]) >= 7 for q in picks):
            picks.append(p)
        if len(picks) >= ntips:
            break
    for i, (ax, ay) in enumerate(picks):
        st = TIPS[hsh(ax, ay, seed + i) % len(TIPS)]
        sw = max(d[0] for d in st) + 1
        sh = max(d[1] for d in st) + 1
        for (dx, dy), rgb in st.items():
            X, Y = ax - sw // 2 + dx, ay - sh + 1 + dy
            if 0 <= X < W and 0 <= Y < H:
                out[(X, Y)] = fona_pixel(th, rgb)

    if shift:
        out = {(x, y + shift): v for (x, y), v in out.items()}
    radar = (110, 70, 40, 0) if not hard else (40, 160, 60, 0)
    nb = grid_frame(out, body, radar)
    shadows = []
    for f in fr[1:]:
        if shift and f['w']:
            f = dict(f)
            f['y'] = f['y'] + shift
        shadows.append(f)
    return W, H, [nb] + shadows


# ---- stage 2: Firestorm flora ------------------------------------------------------------------
def fona_stage(name, th, plan):
    """Composite the FONA plants of PLAN (main plant on its own canvas, clump members at their
    trunks' feet) converted for theater TH. Returns (W, H, frames)."""
    main = plan[0][0]
    W, H, fr = FONA_ART[main]
    mx, my = fona_foot(main)
    seed = int(name[4:]) * 13 + (0 if th == 'T' else 5)
    layers = []
    for i, (n, dx, dy) in enumerate(plan):
        fx, fy = fona_foot(n)
        ox, oy = mx + dx - fx, my + dy - fy
        b, s = fona_layer(n, th, ox, oy, seed + i * 17)
        layers.append((my + dy, b, s))
    layers.sort(key=lambda l: l[0])            # back (higher on screen) first
    body, shadow = {}, {}
    for _, b, s in layers:
        body.update({p: v for p, v in b.items() if 0 <= p[0] < W and 0 <= p[1] < H})
        shadow.update({p: v for p, v in s.items() if 0 <= p[0] < W and 0 <= p[1] < H})
    f0 = fr[0]
    return W, H, [grid_frame(body, f0, (40, 170, 60, 0)), grid_frame(shadow, fr[1], (0, 0, 0, 0))]


PLANS = None


def mutate(name, th, stage):
    """Returns (W, H, frames) of the mutated SHP built from NAME.<theater ext>."""
    global PLANS
    if stage == 1:
        return blight(name, th, 1)
    if PLANS is None:
        PLANS = match_all()
    plan = PLANS[(name, th)]
    if plan is None:
        return blight(name, th, 2, shift=-FUDGE)
    return fona_stage(name, th, plan)


def fudge(stage):
    return FUDGE if stage == 2 else 0


def draw(cv, W, H, frames, th, cx, cy, mutated, scale_shadow=True, yfudge=0):
    """Draw frame 0 + shadow centred at (cx, cy) the way TerrainClass::Draw_It does."""
    sh = frames[len(frames) // 2]
    cv.blit(W, H, sh, None, cx, cy + yfudge, shadow=True)
    cv.blit(W, H, frames[0], NEON[th] if mutated else ISO[th], cx, cy + yfudge)
