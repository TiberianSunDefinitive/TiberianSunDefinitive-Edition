"""backdrop -- procedural stand-in for the original cameo studio backdrop.

The row colours are NOT invented: they are the median of the outer 4 columns of ten original cameo SHPs
(HMEC HOVR MCV STNK SUBT TICK BGGY HARV CYCL ARTY), measured once and frozen below.  Reading: a bright grey rock
rim at the very top that falls to black within ~8 rows, black wall, a brown ground that starts around row 26 and
brightens toward the bottom.  Fine texture (rock grain, cracked mud) is procedural and only 'in the spirit'.
Pure numpy, deterministic (seeded)."""
import numpy as np

# (row in the 48 row original, r, g, b) -- medians over ten cameos
PROFILE = [(0, 66, 71, 71), (3, 48, 50, 49), (6, 19, 22, 23), (9, 8, 8, 12), (12, 4, 4, 4), (24, 4, 4, 4),
           (27, 12, 6, 6), (30, 30, 22, 12), (33, 30, 22, 10), (36, 48, 33, 16), (39, 62, 44, 20), (42, 82, 62, 32),
           (45, 73, 53, 20), (47, 70, 50, 18)]


def _smooth_noise(h, w, cell, rng):
    gh, gw = h // cell + 3, w // cell + 3
    g = rng.random((gh, gw)).astype(np.float32)
    ys = np.arange(h, dtype=np.float32) / cell
    xs = np.arange(w, dtype=np.float32) / cell
    y0 = ys.astype(int); x0 = xs.astype(int)
    fy = ys - y0; fx = xs - x0
    fy = fy * fy * (3 - 2 * fy); fx = fx * fx * (3 - 2 * fx)
    a = g[y0][:, x0]; b = g[y0][:, x0 + 1]; c = g[y0 + 1][:, x0]; d = g[y0 + 1][:, x0 + 1]
    top = a * (1 - fx)[None] + b * fx[None]
    bot = c * (1 - fx)[None] + d * fx[None]
    return top * (1 - fy)[:, None] + bot * fy[:, None]


def fbm(h, w, base_cell, octaves, seed):
    rng = np.random.default_rng(seed)
    out = np.zeros((h, w), np.float32); amp = 1.0; tot = 0.0; cell = base_cell
    for _ in range(octaves):
        out += amp * _smooth_noise(h, w, max(2, int(cell)), rng); tot += amp; amp *= 0.5; cell /= 2
    return out / tot


def _cracks(h, w, y0, seed):
    """Voronoi edge network on the ground, y squashed 2:1 to read as a flat floor receding."""
    rng = np.random.default_rng(seed)
    n = 70
    px = rng.random(n) * w; py = y0 + rng.random(n) * (h - y0)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    d1 = np.full((h, w), 1e9, np.float32); d2 = d1.copy()
    for i in range(n):
        d = np.sqrt((xx - px[i]) ** 2 + ((yy - py[i]) * 1.9) ** 2)
        m = d < d1
        d2 = np.where(m, d1, np.where(d < d2, d, d2)); d1 = np.where(m, d, d1)
    return d2 - d1          # ~0 on cell borders


def make(w=256, h=192, kind='studio', seed=7):
    """returns float32 (h, w, 3) 0..255 and the ground horizon row"""
    rows = np.array([p[0] for p in PROFILE], np.float32) * (h / 48.0)
    ys = np.arange(h, dtype=np.float32)
    base = np.stack([np.interp(ys, rows, [p[c] for p in PROFILE]) for c in (1, 2, 3)], 1).astype(np.float32)
    img = np.repeat(base[:, None, :], w, 1)
    horizon = int(round(26.5 * h / 48))
    n_fine = fbm(h, w, 6, 4, seed)
    n_mid = fbm(h, w, 24, 3, seed + 1)
    if kind == 'studio':
        # rock rim at the top: strong grain, arch-like (brighter in the middle)
        rim = np.clip(1 - ys / (9 * h / 48.0), 0, 1)[:, None, None]
        arch = 0.65 + 0.7 * np.exp(-((np.arange(w, dtype=np.float32) - w * 0.5) / (w * 0.55)) ** 2)[None, :, None]
        img = img * (1 + rim * (arch - 1)) * (0.8 + 0.5 * (n_fine[..., None] - 0.5) * (0.3 + rim))
        # ground: mud tone modulated by mid noise, darker cracks, brighter toward the viewer
        g = (ys >= horizon)[:, None]
        cr = _cracks(h, w, horizon, seed + 5)
        crack = np.clip(1 - cr / 2.6, 0, 1)              # 1 on a crack line
        tone = 0.95 + 0.5 * (n_mid - 0.5) + 0.35 * (n_fine - 0.5)
        gimg = base[:, None, :] * tone[..., None] * (1 - 0.45 * crack[..., None])
        # soften the horizon transition a little
        t = np.clip((ys - horizon) / 5.0, 0, 1)[:, None, None]
        img = np.where(g[..., None], gimg * t + img * (1 - t), img)
        # slight vignette
        vx = np.abs(np.arange(w, dtype=np.float32) - w / 2) / (w / 2)
        img *= (1 - 0.22 * vx ** 2)[None, :, None]
    else:                                                   # 'sky': cloudy grey, for aircraft cameos
        c = fbm(h, w, 40, 5, seed + 9)
        lo = np.array([60, 62, 64], np.float32); hi = np.array([150, 152, 152], np.float32)
        img = lo + (hi - lo) * np.clip((c - 0.3) * 2.2, 0, 1)[..., None]
        img *= (0.55 + 0.55 * (ys / h))[:, None, None]
        horizon = int(h * 0.7)
    return np.clip(img, 0, 255).astype(np.float32), horizon
