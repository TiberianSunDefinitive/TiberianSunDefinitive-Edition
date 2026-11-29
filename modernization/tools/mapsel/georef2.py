import numpy as np
from scipy import ndimage, optimize
from PIL import Image
from georef import inverse, forward, sample_land, earth, map_area, image_land

_COAST = None
def coast_points():
    global _COAST
    if _COAST is None:
        e = earth() > 0.5
        e = e[::2, ::2]
        edge = e != ndimage.binary_erosion(e)
        ys, xs = np.nonzero(edge)
        H, W = e.shape
        _COAST = (90 - (ys + 0.5) / H * 180, (xs + 0.5) / W * 360 - 180)
    return _COAST

class Fitter:
    def __init__(self, rgb, guess):
        self.area = map_area()
        self.land = image_land(rgb) > 0.5
        inner = ndimage.binary_erosion(self.area, iterations=3)
        self.coast = (self.land != ndimage.binary_erosion(self.land)) & inner
        self.dt = np.minimum(ndimage.distance_transform_edt(~self.coast), 25.0)
        lat, lon = coast_points()
        g = guess
        sel = (np.abs(lat - g[0]) < 35) & (np.abs(((lon - g[1] + 180) % 360) - 180) < 50)
        self.clat, self.clon = lat[sel], lon[sel]
        ys, xs = np.nonzero(self.area)
        k = 4
        self.xs, self.ys = xs[::k].astype(float), ys[::k].astype(float)
        self.tgt = self.land[ys, xs][::k].astype(np.float32)
        self.ncoast = max(1, self.coast.sum())

    def project(self, p):
        X, Y, front = forward(p[:6], self.clat, self.clon)
        e2, e3, e4 = (list(p[6:9]) + [0, 0, 0])[:3]
        # forward() ignores the affine part; undo it: [dx,dy] = A^-1 [dx', dy']... approximate by solving
        cx, cy = p[4], p[5]
        dx, dy = X - cx, Y - cy
        a, b, c, d = 1.0, e2, e3, 1 + e4
        det = a * d - b * c
        X = cx + (d * dx - b * dy) / det
        Y = cy + (-c * dx + a * dy) / det
        return X, Y, front

    def objective(self, p):
        lat, lon, ok = inverse(p, self.xs, self.ys)
        s = np.where(ok, sample_land(lat, lon), 0.0) > 0.5
        area_err = np.mean(s != (self.tgt > 0.5))
        X, Y, front = self.project(p)
        xi, yi = np.round(X).astype(int), np.round(Y).astype(int)
        inside = front & (xi >= 0) & (xi < 640) & (yi >= 0) & (yi < 400)
        inside[inside] = self.area[yi[inside], xi[inside]]
        if inside.sum() < 50:
            return 2.0
        ch = self.dt[yi[inside], xi[inside]].mean() / 25.0
        img = np.zeros((400, 640), bool)
        img[yi[inside], xi[inside]] = True
        back = np.minimum(ndimage.distance_transform_edt(~img), 25.0)[self.coast].mean() / 25.0
        ch = 0.5 * ch + back
        pen = 0.0
        if len(p) > 6:
            pen = 2.0 * float(np.sum(np.square(p[6:9])))
        return area_err + ch + pen

def fit2(rgb, guess, spread=1.0):
    f = Fitter(rgb, guess)
    lat0, lon0, R = guess
    cands = []
    for dlat in np.array([-6, -3, 0, 3, 6]) * spread:
        for dlon in np.array([-9, -6, -3, 0, 3, 6, 9]) * spread:
            for k in (0.55, 0.7, 0.85, 1.0, 1.2, 1.45, 1.75):
                for rot in (-4, 2, 8, 14):
                    p = np.array([lat0 + dlat, lon0 + dlon, R * k, rot, 320, 150.0])
                    cands.append((f.objective(p), p))
    cands.sort(key=lambda c: c[0])
    best = None
    for s, p in cands[:8]:
        r = optimize.minimize(f.objective, p, method='Powell', options={'xtol': 1e-3, 'ftol': 1e-6, 'maxfev': 4000})
        if best is None or r.fun < best[0]:
            best = (r.fun, r.x)
    p = np.concatenate([best[1], [0, 0, 0]])
    r = optimize.minimize(f.objective, p, method='Powell', options={'xtol': 1e-4, 'ftol': 1e-7, 'maxfev': 8000})
    if r.fun < best[0]:
        best = (r.fun, r.x)
    p = best[1]
    if len(p) == 6:
        p = np.concatenate([p, [0, 0, 0]])
    # Quality: median distance (px) from image coast pixels to fitted coast, via projected coast DT.
    X, Y, front = f.project(p)
    fit_img = np.zeros((400, 640), bool)
    xi, yi = np.round(X).astype(int), np.round(Y).astype(int)
    ok = front & (xi >= 0) & (xi < 640) & (yi >= 0) & (yi < 400)
    fit_img[yi[ok], xi[ok]] = True
    d = ndimage.distance_transform_edt(~fit_img)[f.coast]
    return p, best[0], float(np.median(d)), float(np.percentile(d, 80))
