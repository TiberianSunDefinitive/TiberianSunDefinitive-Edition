"""plates.py: clean steel plates for every building, in place of the cut-out old ones.

    py -I plates.py KEY ...      prints what it finds

The plates of the first drawings have torn edges where crates, wire and bags were cut away. Their PLACE is right, their pixels are not.
detect(): every plate in an old picture as a clean shape: two upright sides, top and bottom on the wall's slope (+-0.5), its slits.
render(): that shape as a rendered plate (bevel, rivets, recessed slit, fine grain) in neutral grey, with its coverage. Used in the plan
(magenta) and again in the finished picture (keep_paint.py), so a plate never passes through the image model. The banner is not touched.
"""
import os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P


def banner(c):
    """A tall accent piece without a slit."""
    return c.sum() > 700 and c.shape[0] > 1.35 * c.shape[1] and (ndi.binary_fill_holes(c) & ~c).sum() < 60


def quad(c, x0, y0, q=.04):
    """Mask -> (xa, xb, slope, top, bottom): y = slope * x + top / bottom, pixel edges, robust against bites and notches."""
    ys, xs = np.nonzero(c); n = c.sum(0); on = np.nonzero(n > .35 * np.percentile(n, 80))[0]; xa, xb = on[0] + x0, on[-1] + 1 + x0; best = None
    col = np.nonzero(c.any(0))[0]; t = np.array([np.nonzero(c[:, i])[0][0] for i in col]) + y0; b = np.array([np.nonzero(c[:, i])[0][-1] + 1 for i in col]) + y0; cx = col + x0 + .5
    for s in (.5, -.5):
        r, u = t - s * cx, b - s * cx; e = np.abs(r - np.median(r)).mean() + np.abs(u - np.median(u)).mean()
        if best is None or e < best[0]: best = (e, s, np.median(r), np.percentile(u, 75))
    return [float(xa), float(xb), best[1], float(best[2]), float(best[3])]


def detect(d):
    m = np.asarray(Image.open(d + '/master4x.png')).astype(int); a = np.asarray(Image.open(d + '/accent4x.png')); k = ndi.binary_opening(a > 110, iterations=1); lb, n = ndi.label(k); out = []
    for j, b in enumerate(ndi.find_objects(lb), 1):
        c = lb[b] == j
        if c.sum() < 250 or c.sum() / c.size < .4 or banner(c): continue
        q = quad(c, b[1].start, b[0].start); q[3] -= .5; q[4] += .5; xa, xb, s, t, u = q
        if xb - xa < 12 or u - t < 8: continue
        yy, xx = np.mgrid[b]; v = yy + .5 - s * (xx + .5); ins = (xx > xa + 3) & (xx < xb - 4) & (v > t + 3) & (v < u - 3)
        hl, hn = ndi.label(ndi.binary_opening(ins & (m[b][..., :3].max(-1) < 75), iterations=1)); sl = []
        for i, hb in enumerate(ndi.find_objects(hl), 1):
            h = hl[hb] == i
            if h.sum() < 24 or h.shape[1] < 7: continue
            z = quad(h, b[1].start + hb[1].start, b[0].start + hb[0].start)
            if abs(s - z[2]) > .01: z = [z[0], z[1], s, float(np.median(v[hb][h])) - 2.5, float(np.median(v[hb][h])) + 2.5]
            z[3:] = [(z[3] + z[4]) / 2 - max(2.5, (z[4] - z[3]) / 2), (z[3] + z[4]) / 2 + max(2.5, (z[4] - z[3]) / 2)]
            if .15 * (u - t) < (z[3] + z[4]) / 2 - t < .85 * (u - t): sl.append(z)
        out.append(dict(plate=q, slits=sl))
    return out


def render(h, w, plates, k=1., SS=4):
    """k: size of a texel of the 4x grid in output pixels. Returns neutral rgb, plate coverage, coverage of slits and rivet shadows (no house colour)."""
    SS = SS if k <= 1 else 2; H, W = h * SS, w * SS; yy, xx = np.mgrid[:H, :W].astype(np.float32); xx = (xx + .5) / SS / k; yy = (yy + .5) / SS / k
    L = np.full((H, W), 168., np.float32); A = np.zeros((H, W), np.float32); D = np.zeros((H, W), np.float32)
    g = np.random.default_rng(3).standard_normal((int(h / k) + 2, int(w / k) + 2)).astype(np.float32); g = ndi.gaussian_filter(g, .7); g /= g.std()
    g = cv2.resize(g, (W, H), interpolation=cv2.INTER_LINEAR)
    for p in plates:
        xa, xb, s, t, u = p['plate']; v = yy - s * xx; ins = (xx >= xa) & (xx < xb) & (v >= t) & (v < u); A[ins] = 1
        l = np.full((H, W), 166., np.float32) + (3.2 * g) - 14 * (v - t) / max(u - t, 1)
        l = np.where(xb - xx < 1.1, 108, l); l = np.where(u - v < 1.2, 96, l); l = np.where(xx - xa < .9, 190, l); l = np.where(v - t < 1.0, 204, l)
        wd, hg = xb - xa, u - t; sl = sorted(p['slits'])
        if len(sl) == 2 and wd > 1.2 * hg:                       # two plates side by side
            c = (sl[0][1] + sl[1][0]) / 2; l = np.where(abs(xx - c) < .55, 70, l); l = np.where((xx - c >= .55) & (xx - c < 1.3) & (u - v > 1.2), 204, l); cols = [(xa, c), (c, xb)]
        else: cols = [(xa, xb)]
        for a, b in cols:
            nx, ny = max(2, round((b - a) / 8.5)), max(2, round(hg / 8.5)); X = np.linspace(a + 3.2, b - 3.4, nx); V = np.linspace(t + 3.4, u - 3.6, ny)
            for i, x in enumerate(X):
                for j, o in enumerate(V):
                    if 0 < i < nx - 1 and 0 < j < ny - 1: continue
                    y = o + s * x; r = np.hypot(xx - x, yy - y); q = np.hypot(xx - x - .5, yy - y - .7)
                    l = np.where((q < 1.25) & ins, 104, l); l = np.where(r < 1.05, np.where((xx - x) + (yy - y) < -.1, 232, 186), l)
        for z in sl:
            za, zb, _, zt, zu = z; e = (xx > za - 1) & (xx < zb + 1) & (v > zt - 1) & (v < zu + 1); l = np.where(e, np.where(v > zu, 214, 112), l)
            e = (xx > za) & (xx < zb) & (v > zt) & (v < zu); l = np.where(e, np.where(v > zu - .9, 34, 14), l); D[e] = 1
        L[ins] = l[ins]
    f = lambda x: cv2.resize(x, (w, h), interpolation=cv2.INTER_AREA)
    a = f(A); n = f(L * A) / np.maximum(a, 1e-3); return np.dstack([n] * 3), a, f(D)


if __name__ == '__main__':
    for k in sys.argv[1:]:
        r = detect(os.path.join(P.OUT, 'fitted', k)); print(k, len(r), [[round(x, 1) for x in p['plate']] + [len(p['slits'])] for p in r])
