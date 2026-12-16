"""Small local drawing kit for the clean pods (wave 3800, owner-12): supersampled panels, steel tubes, crisp rust."""
import json, os, shutil
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ni
G = 'F:/SUN-DEV/modernization/graphics/garrison_art'
S = 6
STEEL = [(-1, (34, 34, 33)), (-.72, (92, 92, 90)), (-.3, (146, 146, 143)), (.1, (116, 116, 113)), (.6, (78, 78, 76)), (1, (28, 28, 27))]

def scaled(p, k, tint=(1, 1, 1)): return [(s, tuple(c * k * t for c, t in zip(q, tint))) for s, q in p]

def cover(w, h, pts):
    im = Image.new('L', (w * S, h * S)); ImageDraw.Draw(im).polygon([(x * S, y * S) for x, y in pts], fill=255)
    return np.asarray(im).reshape(h, S, w, S).mean((1, 3)) / 255

class Art:
    """Draws at S times the size inside one window of the picture."""
    def __init__(s, key, win, seed=1):
        s.key = key; s.x0, s.y0, x1, y1 = win; s.w, s.h = x1 - s.x0, y1 - s.y0
        s.full = np.asarray(Image.open(f'{G}/fitted/{key}/master4x.png').convert('RGBA')).astype(float)
        s.rgb = np.zeros((s.h * S, s.w * S, 3)); s.a = np.zeros((s.h * S, s.w * S))
        yy, xx = np.mgrid[0:s.h * S, 0:s.w * S]; s.X = (xx + .5) / S + s.x0; s.Y = (yy + .5) / S + s.y0
        s.rng = np.random.default_rng(seed)
    def mask(s, pts):
        im = Image.new('L', (s.w * S, s.h * S)); ImageDraw.Draw(im).polygon([((x - s.x0) * S, (y - s.y0) * S) for x, y in pts], fill=255)
        return np.asarray(im) > 0
    def put(s, m, col, al=1.):
        al = np.where(m, al, 0.)[..., None]; s.rgb = s.rgb * (1 - al) + np.asarray(col, float) * al
        s.a = np.maximum(s.a, np.where(m, 1., 0.) if np.min(al[m]) >= .999 else 0) if m.any() else s.a
    def noise(s, size, seed):
        n = ni.gaussian_filter(np.random.default_rng(seed).normal(size=(s.h * S, s.w * S)), size * S); return n / n.std()
    def panel(s, pts, c0, c1, p0, p1, grain=2.5):
        m = s.mask(pts); d = np.subtract(p1, p0).astype(float)
        t = (((s.X - p0[0]) * d[0] + (s.Y - p0[1]) * d[1]) / (d @ d)).clip(0, 1)[..., None]
        c = np.asarray(c0, float) * (1 - t) + np.asarray(c1, float) * t
        lum = c.mean(-1, keepdims=True) / 60
        s.put(m, c + (s.noise(.45, 7) * grain * lum.clip(.35, 1.4)[..., 0])[..., None] + (s.noise(5, 9) * 1.6 * lum.clip(.3, 1.2)[..., 0])[..., None])
        return m
    def rust(s, pts, seed, thr, col=(112, 72, 38), size=2.2, focus=None, soft=.94):
        m = s.mask(pts); n = s.noise(size, seed) * .85 + s.noise(size * .42, seed + 50) * .22
        if focus is not None:
            (fx, fy), r = focus; n = n + 1.4 - np.hypot(s.X - fx, (s.Y - fy)) / r * 1.4
        k = np.asarray(col, float) * (1 + .07 * s.noise(.7, seed + 99)[..., None])
        s.put(m & (n > thr - .16), np.asarray(col) * .62, .55); s.put(m & (n > thr), k, soft)
    def line(s, pts, w, prof=None, al=1.):
        """Tube or seam through the points; w = full width. Profile runs from the upper/left side (-1) to the lower/right side (+1)."""
        prof = prof or STEEL; best = np.full(s.X.shape, 1e9); side = np.zeros(s.X.shape)
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            dx, dy = bx - ax, by - ay; L = np.hypot(dx, dy); t = (((s.X - ax) * dx + (s.Y - ay) * dy) / L ** 2).clip(0, 1)
            d = np.hypot(s.X - ax - t * dx, s.Y - ay - t * dy); nx, ny = -dy / L, dx / L
            if ny < 0 or (abs(ny) < .2 and nx < 0): nx, ny = -nx, -ny
            sg = np.sign((s.X - ax) * nx + (s.Y - ay) * ny); k = d < best; best = np.where(k, d, best); side = np.where(k, sg * d, side)
        u = (side / (w / 2)).clip(-1, 1); xs = [p[0] for p in prof]
        c = np.stack([np.interp(u, xs, [p[1][i] for p in prof]) for i in range(3)], -1)
        s.put(best <= w / 2, c * (1 + .035 * s.noise(.5, 21)[..., None]), al)
    def dark(s, pts, w, al=.6, col=(6, 7, 8)): s.line(pts, w, [(-1, col), (1, col)], al)
    def down(s):
        a = s.a.reshape(s.h, S, s.w, S).mean((1, 3)); p = (s.rgb * s.a[..., None]).reshape(s.h, S, s.w, S, 3).mean((1, 3))
        return p, a
    def finish(s, region, also=None):
        """region = polygons taken out of the accepted picture (anti-aliased); the drawing shows there, the rest stays to the pixel."""
        H, W = s.full.shape[:2]; R = np.zeros((H, W))
        for p in region: R = np.maximum(R, cover(W, H, p))
        fa = s.full[..., 3] / 255; fp = s.full[..., :3] * fa[..., None]
        dp = np.zeros((H, W, 3)); da = np.zeros((H, W)); p, a = s.down()
        dp[s.y0:s.y0 + s.h, s.x0:s.x0 + s.w] = p; da[s.y0:s.y0 + s.h, s.x0:s.x0 + s.w] = a
        if also: dp, da = also(dp, da)
        A = fa * (1 - R) + da * R; C = fp * (1 - R[..., None]) + dp * R[..., None]
        out = s.full.copy(); k = R > 0
        out[k, 3] = (A * 255)[k]; out[k, :3] = (C / np.maximum(A, 1e-6)[..., None])[k]
        out = out.round().clip(0, 255).astype('uint8'); out[out[..., 3] < 3] = 0
        s.save(out); return out
    def save(s, out):
        save(s.key, s.full.astype('uint8'), out)

def save(key, old, out):
    d = f'{G}/clean/{key}'; b = f'{G}/superseded/clean_from_redraw/{key}'
    if os.path.isdir(d) and not os.path.exists(b) and 'cleanpod' not in open(f'{d}/fit.json').read(): shutil.copytree(d, b)
    os.makedirs(d, exist_ok=True)
    f = json.load(open(f'{G}/fitted/{key}/fit.json')); f['clean'] = {'source': 'cleanpod (local)', 'garrisoned_from': f.get('source')}
    Image.fromarray(out).save(f'{d}/master4x.png'); json.dump(f, open(f'{d}/fit.json', 'w'))
    q = old.copy(); q[q[..., 3] < 3] = 0
    Image.fromarray(((q != out).any(-1) * 255).astype('uint8')).save(f'{d}/mask.png')
