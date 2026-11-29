"""themes -- procedural per-faction cameo backdrops (no borrowed images, pure numpy, deterministic).

    make(theme, kind='ground'|'sky', w=256, h=192) -> (float32 (h, w, 3) 0..255, horizon_row)

theme: 'gdi'  cool steel hangar wall, amber rim light, clean plated floor with a parade lane
       'nod'  dark volcanic basalt, deep red glow from behind/below, cracked floor with faint red seams, faint hex + scan-lines
       'forgotten'  weathered concrete, Tiberium green glow and crystal spurs
kind 'ground' = wall + floor (units, structures, infantry, super weapons, upgrades); 'sky' = same palette as a sky (aircraft).

Framing rules shared by every theme (so all cameos frame alike): horizon at 52 percent of the height, a soft pool of light
behind the subject centred at (50 percent, 55 percent), low contrast everywhere (luma span of the wall and floor stays small),
vignette 0.22 at the corners, and the floor is brighter toward the viewer.  THEME_INFO gives the lighting colours the
voxel renderer uses so the subject is lit by the same palette as its backdrop.
"""
import numpy as np
from backdrop import fbm, _cracks

HORIZON = 0.52

THEME_INFO = {
    # key light colour, fill colour, rim colour (linear-ish multipliers), shadow tint
    'gdi':       dict(key=(1.00, 0.94, 0.84), fill=(0.28, 0.38, 0.56), rim=(1.00, 0.80, 0.42), rim_k=0.55),
    'nod':       dict(key=(1.00, 0.88, 0.80), fill=(0.34, 0.22, 0.24), rim=(1.00, 0.30, 0.20), rim_k=0.60, exposure=0.55),
    'forgotten': dict(key=(1.00, 0.96, 0.88), fill=(0.30, 0.37, 0.35), rim=(0.62, 0.95, 0.68), rim_k=0.34),
}


def _blur(a, s):
    from vox_render import blur
    return blur(a, s)


def _grid(h, w):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    return yy, xx


def _radial(h, w, cx, cy, rx, ry):
    yy, xx = _grid(h, w)
    d = ((xx - cx * w) / (rx * w)) ** 2 + ((yy - cy * h) / (ry * h)) ** 2
    return np.exp(-d * 1.6).astype(np.float32)


def _mix(a, b, t):
    return a + (b - a) * t


def _vignette(img, k=0.22):
    h, w = img.shape[:2]
    yy, xx = _grid(h, w)
    vx = (xx - w / 2) / (w / 2); vy = (yy - h * 0.55) / (h * 0.65)
    v = np.clip(vx * vx * 0.8 + vy * vy * 0.5, 0, 1.4)
    return img * (1 - k * v)[..., None]


# ------------------------------------------------------------------ GDI
def _gdi_ground(w, h, seed):
    hz = int(round(HORIZON * h))
    yy, xx = _grid(h, w)
    ys = yy[:, 0]
    n1 = fbm(h, w, 6, 3, seed); n2 = fbm(h, w, 40, 3, seed + 1)
    img = np.zeros((h, w, 3), np.float32)
    # wall: steel blue-grey, a little lighter in the middle, darker at the very top
    t = np.clip(ys / hz, 0, 1)[:, None]
    wall = _mix(np.array([30, 38, 50], np.float32), np.array([52, 62, 76], np.float32), t[..., None] * np.ones((1, w, 1)))
    wall = wall * (0.94 + 0.12 * (n2[..., None] - 0.5) + 0.05 * (n1[..., None] - 0.5))
    # vertical panel seams (dark line + faint highlight) and a horizontal beam band
    pw = w / 5.0
    seam = np.abs(((xx + pw * 0.5) % pw) - pw / 2)
    wall *= (1 - 0.16 * np.clip(1 - seam / 1.2, 0, 1))[..., None]
    wall *= (1 + 0.07 * np.clip(1 - np.abs(seam - 2.2) / 1.2, 0, 1))[..., None]
    band = np.exp(-((ys - hz * 0.42) / (hz * 0.05)) ** 2)[:, None]
    wall = wall + band[..., None] * np.array([12, 15, 20], np.float32) * 0.4
    # golden rim light across the top edge of the wall and a warm pool behind the subject
    rim = np.exp(-(ys / (hz * 0.22)) ** 2)[:, None] * (0.55 + 0.45 * np.exp(-((xx[0] - w / 2) / (w * 0.5)) ** 2))[None, :]
    wall = wall + rim[..., None] * np.array([60, 44, 16], np.float32) * 1.7
    pool = _radial(h, w, 0.5, 0.50, 0.40, 0.30)
    wall = wall + pool[..., None] * np.array([34, 26, 12], np.float32)
    # floor: plated steel-blue, brighter toward the viewer, plate lines in perspective, one faint amber parade lane
    f = np.clip((ys - hz) / (h - hz), 0, 1)
    fl = _mix(np.array([34, 40, 50], np.float32), np.array([62, 68, 78], np.float32), (f ** 0.8)[:, None, None] * np.ones((1, w, 1)))
    fl = fl * (0.95 + 0.10 * (n2[..., None] - 0.5) + 0.07 * (n1[..., None] - 0.5))
    z = 1.0 / np.maximum(f, 0.015)                      # depth ~ 1/f
    zline = np.abs(((np.log(z + 0.6)[:, None] * 5.2) % 1.0) - 0.5) * 2         # horizontal plate seams, geometric
    hl = np.clip(1 - (1 - zline) / 0.07, 0, 1) if False else np.clip((zline - 0.93) / 0.07, 0, 1)
    f2 = f[:, None]
    vp = (xx - w / 2) / np.maximum(f2 * w * 0.9 + 6, 1)             # perspective column coordinate
    vline = np.abs(((vp * 1.6 + 0.5) % 1.0) - 0.5) * 2
    vl = np.clip((vline - 0.94) / 0.06, 0, 1)
    seamf = np.clip(hl + vl, 0, 1) * (f2 > 0.01)
    fl = fl * (1 - 0.18 * seamf[..., None])
    lane = np.exp(-(((xx - w * 0.5) * 0.9 / np.maximum(f2 * w * 0.9 + 6, 1)) - 1.15) ** 2 / 0.0018)
    lane += np.exp(-(((xx - w * 0.5) * 0.9 / np.maximum(f2 * w * 0.9 + 6, 1)) + 1.15) ** 2 / 0.0018)
    fl = fl + (lane * np.clip(f2 * 3, 0, 1) * 0.55)[..., None] * np.array([90, 66, 14], np.float32) * 0.9
    sheen = _radial(h, w, 0.5, 0.78, 0.38, 0.17)
    fl = fl + sheen[..., None] * np.array([26, 24, 18], np.float32)
    g = (ys >= hz)[:, None, None]
    tt = np.clip((ys - hz) / 3.0, 0, 1)[:, None, None]
    img = np.where(g, fl * tt + wall * (1 - tt) * 0.9, wall)
    # dark contact line where wall meets floor
    img *= (1 - 0.25 * np.exp(-((ys - hz) / 2.2) ** 2))[:, None, None]
    return img, hz


def _gdi_sky(w, h, seed):
    yy, xx = _grid(h, w); ys = yy[:, 0] / h
    top = np.array([40, 56, 84], np.float32); bot = np.array([128, 124, 120], np.float32); glow = np.array([200, 150, 80], np.float32)
    img = _mix(top, bot, (ys ** 1.2)[:, None, None] * np.ones((1, w, 1)))
    c = fbm(h, w, 36, 5, seed + 3)
    cl = np.clip((c - 0.42) * 2.6, 0, 1)
    shade = (0.55 + 0.45 * ys)[:, None]
    img = _mix(img, np.array([150, 156, 168], np.float32) * shade[..., None], (cl * 0.55)[..., None])
    hg = np.exp(-((ys - 0.92) / 0.18) ** 2)[:, None] * (0.6 + 0.4 * np.exp(-((xx[0] / w - 0.5) / 0.4) ** 2))[None]
    img = img + hg[..., None] * glow * 0.32
    rim = _radial(h, w, 0.5, 0.45, 0.45, 0.35)
    img = img + rim[..., None] * np.array([24, 20, 10], np.float32)
    return img, int(h * 0.74)


# ------------------------------------------------------------------ Nod
def _hex_overlay(h, w, size=14.0):
    yy, xx = _grid(h, w)
    # hex lattice distance field (pointy-top), thin lines
    q = (xx * np.sqrt(3) / 3 - yy / 3) / size
    r = (yy * 2 / 3) / size
    x_, z_ = q, r; y_ = -x_ - z_
    rx, ry, rz = np.round(x_), np.round(y_), np.round(z_)
    dx, dy, dz = np.abs(rx - x_), np.abs(ry - y_), np.abs(rz - z_)
    m1 = (dx > dy) & (dx > dz); m2 = (~m1) & (dy > dz)
    rx = np.where(m1, -ry - rz, rx); rz = np.where((~m1) & (~m2), -rx - ry, rz)
    cx = size * np.sqrt(3) * (rx + rz / 2); cy = size * 1.5 * rz
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / size
    return np.clip((d - 0.80) / 0.12, 0, 1) * np.clip((1.0 - d) / 0.1 + 1, 0, 1)


def _nod_ground(w, h, seed):
    hz = int(round(HORIZON * h))
    yy, xx = _grid(h, w); ys = yy[:, 0]
    n1 = fbm(h, w, 5, 4, seed); n2 = fbm(h, w, 28, 4, seed + 1); n3 = fbm(h, w, 90, 2, seed + 2)
    ridge = 1 - np.abs(fbm(h, w, 18, 4, seed + 11) - 0.5) * 2
    rock = 0.45 + 1.0 * (n2 - 0.5) + 0.7 * (n1 - 0.5) + 0.9 * np.clip(ridge - 0.7, 0, 1)
    base = np.array([26, 19, 21], np.float32)
    wall = base * rock[..., None]
    # basalt column hints: vertical streaking noise
    st = fbm(h, w, 8, 3, seed + 4)
    sx = fbm(h // 8 + 2, w, 5, 3, seed + 6)
    sx = np.repeat(sx, 8, 0)[:h]
    wall *= (0.90 + 0.22 * (sx[..., None] - 0.5))
    # deep red glow from behind: strongest at the horizon, fading upward, modulated by lava-vein noise
    gl = np.clip(1 - (hz - ys) / (hz * 1.0), 0, 1)[:, None] ** 1.4
    gl = gl * (0.25 + 1.3 * n3) * (0.6 + 0.8 * n2) * (0.7 + 0.5 * np.exp(-((xx - w / 2) / (w * 0.45)) ** 2))
    wall = wall + gl[..., None] * np.array([92, 18, 10], np.float32) * 0.6
    # faint hex motif on the wall, red, very low alpha
    hx = _hex_overlay(h, w, 15.0)
    wall = wall + (hx * np.clip(1 - (ys / hz), 0, 1)[:, None] * 0.65 + hx * gl * 0.4)[..., None] * np.array([40, 8, 6], np.float32) * 0.5
    # floor: dark rock, red under-glow near the horizon, cracks with a dim red seam
    f = np.clip((ys - hz) / (h - hz), 0, 1)
    cr = _cracks(h, w, hz, seed + 5)
    crack = np.clip(1 - cr / 2.2, 0, 1)
    fl = np.array([30, 22, 24], np.float32) * (0.65 + 0.8 * (n2[..., None] - 0.5) + 0.45 * (n1[..., None] - 0.5)) \
        * (0.8 + 0.35 * (f ** 0.7))[:, None, None]
    fl = fl * (1 - 0.55 * crack[..., None])
    glowf = np.exp(-((ys - hz) / ((h - hz) * 0.55)) ** 2)[:, None] * (0.5 + 0.7 * n3)
    fl = fl + glowf[..., None] * np.array([70, 14, 8], np.float32) * 0.385      # horizon red glow -30 percent
    fl = fl + (crack * glowf * 0.8 + crack * 0.18 * f[:, None])[..., None] * np.array([120, 24, 10], np.float32) * 0.30      # crack seams -40 percent
    g = (ys >= hz)[:, None, None]
    tt = np.clip((ys - hz) / 3.0, 0, 1)[:, None, None]
    img = np.where(g, fl * tt + wall * (1 - tt), wall)
    pool = _radial(h, w, 0.5, 0.58, 0.36, 0.28)
    img = img + pool[..., None] * np.array([40, 34, 34], np.float32) * 0.6      # neutral dark-grey pool so red trims separate
    img *= (1 - 0.18 * np.exp(-((ys - hz) / 2.0) ** 2))[:, None, None]
    # scan lines (very faint)
    img *= (1 - 0.045 * ((np.arange(h) % 3) == 0))[:, None, None]
    return img, hz


def _nod_sky(w, h, seed):
    yy, xx = _grid(h, w); ys = yy[:, 0] / h
    top = np.array([14, 10, 14], np.float32); bot = np.array([84, 22, 14], np.float32)
    img = _mix(top, bot, (ys ** 1.7)[:, None, None] * np.ones((1, w, 1)))
    c = fbm(h, w, 34, 5, seed + 3)
    cl = np.clip((c - 0.40) * 2.6, 0, 1)
    img = _mix(img, np.array([48, 30, 32], np.float32) * (0.4 + 0.9 * ys)[:, None, None], (cl * 0.65)[..., None])
    hg = np.exp(-((ys - 0.95) / 0.2) ** 2)[:, None] * (0.6 + 0.4 * np.exp(-((xx[0] / w - 0.5) / 0.4) ** 2))[None]
    img = img + hg[..., None] * np.array([150, 36, 18], np.float32) * 0.245
    hx = _hex_overlay(h, w, 15.0)
    img = img + (hx * 0.5 * (0.3 + ys)[:, None])[..., None] * np.array([40, 8, 6], np.float32) * 0.12      # hex band kept under 15 percent
    img *= (1 - 0.045 * ((np.arange(h) % 3) == 0))[:, None, None]
    return img, int(h * 0.74)


# ------------------------------------------------------------------ Forgotten
def _crystals(h, w, hz, seed):
    """soft Tiberium crystal spurs rising from the floor line at the far left and right (alpha map 0..1)."""
    rng = np.random.default_rng(seed)
    yy, xx = _grid(h, w)
    a = np.zeros((h, w), np.float32)
    for side in (0, 1):
        for i in range(7):
            bx = (rng.random() * 0.20 + 0.01) * w if side == 0 else w - (rng.random() * 0.20 + 0.01) * w
            by = hz + rng.random() * (h - hz) * 0.55 + 4
            ht = (0.22 + rng.random() * 0.45) * hz
            wd = 3.5 + rng.random() * 7
            lean = (rng.random() - 0.5) * 0.5 + (0.15 if side == 0 else -0.15)
            t = np.clip((by - yy) / ht, 0, 1.2)
            cx = bx + lean * (by - yy)
            half = wd * 0.5 * np.clip(1 - t, 0, 1) ** 0.7
            a = np.maximum(a, ((np.abs(xx - cx) < half) & (yy <= by) & (t < 1)).astype(np.float32) * (0.55 + 0.45 * rng.random()))
    return a


def _forg_ground(w, h, seed):
    hz = int(round(HORIZON * h))
    yy, xx = _grid(h, w); ys = yy[:, 0]
    n1 = fbm(h, w, 5, 4, seed); n2 = fbm(h, w, 30, 4, seed + 1); n3 = fbm(h, w, 80, 2, seed + 2)
    sx = np.repeat(fbm(h // 10 + 2, w, 6, 3, seed + 7), 10, 0)[:h]       # vertical rain streaks
    t = np.clip(ys / hz, 0, 1)[:, None]
    wall = _mix(np.array([46, 47, 42], np.float32), np.array([70, 70, 62], np.float32), t[..., None] * np.ones((1, w, 1)))
    wall = wall * (0.92 + 0.26 * (n2[..., None] - 0.5) + 0.16 * (n1[..., None] - 0.5) + 0.34 * (sx[..., None] - 0.5))
    # concrete slab seams: vertical seams every ~64 px, horizontal at 1/3 and 2/3 of the wall
    sw = w / 4.0
    seam = np.abs(((xx + sw * 0.35) % sw) - sw / 2)
    wall *= (1 - 0.22 * np.clip(1 - seam / 1.2, 0, 1))[..., None]
    for fy in (0.34, 0.68):
        wall *= (1 - 0.15 * np.exp(-((yy - hz * fy) / 1.0) ** 2))[..., None]
    # Tiberium: crystals at the sides + a green haze rising from the floor line
    cry = _blur(_crystals(h, w, hz, seed + 9), 0.8)
    haze = np.clip(1 - (hz - ys) / (hz * 0.7), 0, 1)[:, None] ** 2.2 * (0.5 + 0.8 * n3)
    wall = wall + haze[..., None] * np.array([18, 60, 26], np.float32) * 0.8
    wall = _mix(wall, np.array([54, 150, 74], np.float32) * (0.6 + 0.5 * n1[..., None]), (cry * 0.6)[..., None])
    wall = wall + _blur(cry, 5)[..., None] * np.array([14, 56, 24], np.float32)
    pool = _radial(h, w, 0.5, 0.50, 0.40, 0.30)
    wall = wall + pool[..., None] * np.array([20, 24, 16], np.float32)
    # floor: weathered concrete with cracks that seep green
    f = np.clip((ys - hz) / (h - hz), 0, 1)
    cr = _cracks(h, w, hz, seed + 5)
    crack = np.clip(1 - cr / 2.4, 0, 1)
    fl = _mix(np.array([44, 44, 40], np.float32), np.array([72, 71, 64], np.float32), (f ** 0.8)[:, None, None] * np.ones((1, w, 1)))
    fl = fl * (0.92 + 0.30 * (n2[..., None] - 0.5) + 0.22 * (n1[..., None] - 0.5))
    fl = fl * (1 - 0.40 * crack[..., None])
    fl = fl + (crack * (0.35 + 0.65 * n3) * 0.9)[..., None] * np.array([26, 92, 40], np.float32) * 0.55
    gl = np.exp(-((ys - hz) / ((h - hz) * 0.45)) ** 2)[:, None] * (0.5 + 0.8 * n3)
    fl = fl + gl[..., None] * np.array([16, 52, 24], np.float32) * 0.6
    fl = fl + _blur(cry, 6)[..., None] * np.array([10, 36, 16], np.float32) * (ys >= hz)[:, None, None]
    g = (ys >= hz)[:, None, None]
    tt = np.clip((ys - hz) / 3.0, 0, 1)[:, None, None]
    img = np.where(g, fl * tt + wall * (1 - tt), wall)
    img *= (1 - 0.22 * np.exp(-((ys - hz) / 2.2) ** 2))[:, None, None]
    return img, hz


def _forg_sky(w, h, seed):
    yy, xx = _grid(h, w); ys = yy[:, 0] / h
    top = np.array([62, 72, 66], np.float32); bot = np.array([124, 134, 112], np.float32)
    img = _mix(top, bot, (ys ** 1.2)[:, None, None] * np.ones((1, w, 1)))
    c = fbm(h, w, 38, 5, seed + 3)
    cl = np.clip((c - 0.42) * 2.4, 0, 1)
    img = _mix(img, np.array([130, 142, 126], np.float32) * (0.55 + 0.5 * ys)[:, None, None], (cl * 0.55)[..., None])
    hg = np.exp(-((ys - 0.95) / 0.2) ** 2)[:, None] * (0.6 + 0.4 * np.exp(-((xx[0] / w - 0.5) / 0.4) ** 2))[None]
    img = img + hg[..., None] * np.array([40, 120, 60], np.float32) * 0.35
    cry = _blur(_crystals(h, w, int(h * 0.9), seed + 9), 1.2)
    img = _mix(img, np.array([60, 150, 80], np.float32), (cry * 0.18)[..., None])
    return img, int(h * 0.74)


_BUILD = {('gdi', 'ground'): _gdi_ground, ('gdi', 'sky'): _gdi_sky, ('nod', 'ground'): _nod_ground, ('nod', 'sky'): _nod_sky,
          ('forgotten', 'ground'): _forg_ground, ('forgotten', 'sky'): _forg_sky}
_CACHE = {}


def make(theme, kind='ground', w=256, h=192, seed=11):
    key = (theme, kind, w, h, seed)
    if key not in _CACHE:
        img, hz = _BUILD[(theme, kind)](w, h, seed)
        img = _vignette(img, 0.22)
        _CACHE[key] = (np.clip(img, 0, 255).astype(np.float32), hz)
    img, hz = _CACHE[key]
    return img.copy(), hz
