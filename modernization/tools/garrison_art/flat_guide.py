"""flat_guide.py: automatic flat colour plan of a sprite. TESTED AND NOT USED: blobs (README, Source fix); plan_guide.py takes only frost() from it.

An image model copies what looks finished. A cleaned but soft picture (destair.py) reads as an airbrushed painting and comes
back as one; a flat plan has nothing on it that can be copied as a brush stroke.

    flat(rgb, mask, scale, opt) -> uint8 RGB at scale (past the outline too), with opt = FLAT[key] or {}

opt: k       tones (default 12)          area   smallest region in 1x pixels (default 14)
     snow    True: blue-white frost is taken out of the planes; solid pieces of it come back as one flat tone (default for A)
"""
import numpy as np, cv2
from scipy import ndimage as ndi


def lab(rgb):
    return cv2.cvtColor((np.clip(rgb, 0, 255) / 255).astype(np.float32), cv2.COLOR_RGB2LAB)


def unlab(l):
    return np.clip(cv2.cvtColor(l.astype(np.float32), cv2.COLOR_LAB2RGB) * 255, 0, 255)


def frost(rgb, mask):
    """Blue-white pixels: snow, frost and icicles of the A theatre."""
    f = rgb.astype(np.float32)
    return mask & (f[..., 2] - f[..., 0] > 14) & (f.max(-1) > 48)


def edges_kept(l, mask, it=3):
    """Dither out, edges kept: per pixel the most even of 12 line-shaped or half-disc windows gives the mean (Nagao/Kuwahara)."""
    wins = []
    yy, xx = np.mgrid[-3:4, -3:4]
    for a in np.deg2rad([0, 26.6, 63.4, 90, 116.6, 153.4]):
        d = xx * np.sin(a) - yy * np.cos(a); t = xx * np.cos(a) + yy * np.sin(a)
        for s in (1, -1):
            wins.append(((s * d > -.5) & (s * d < 1.6) & (abs(t) < 3.3)).astype(np.float32))
    for _ in range(it):
        m = mask.astype(np.float32); best = None
        for w in wins:
            n = cv2.filter2D(m, -1, w, borderType=cv2.BORDER_CONSTANT) + 1e-3
            u = cv2.filter2D(l * m[..., None], -1, w, borderType=cv2.BORDER_CONSTANT) / n[..., None]
            v = cv2.filter2D((l * l).sum(-1) * m, -1, w, borderType=cv2.BORDER_CONSTANT) / n - (u * u).sum(-1)
            v = v + 30 * (n < w.sum() * .5)
            if best is None: best, out = v.copy(), u.copy()
            else:
                q = v < best; best[q] = v[q]; out[q] = u[q]
        l = np.where(mask[..., None], out, l).astype(np.float32)
    return l


def fill(l, known):
    i = ndi.distance_transform_edt(~known, return_indices=True)[1]
    return l[i[0], i[1]]


def regions(l, mask, k, area):
    """k tones, then every region smaller than `area` joins the neighbour it is most like."""
    p = l[mask].astype(np.float32)
    cv2.setRNGSeed(3)
    _, q, c = cv2.kmeans(p, k, None, (3, 60, .2), 4, cv2.KMEANS_PP_CENTERS)
    t = np.full(mask.shape, -1); t[mask] = q[:, 0]
    r = np.zeros(mask.shape, int); n = 0
    for i in range(k):
        a, m = ndi.label(t == i); r[a > 0] = a[a > 0] + n; n += m
    while True:
        sz = np.bincount(r.ravel(), minlength=n + 1); sz[0] = 10 ** 9; sz[sz == 0] = 10 ** 9; i = int(sz.argmin())
        if sz[i] >= area: break
        me = r == i; nb = np.unique(r[ndi.binary_dilation(me) & ~me]); nb = nb[nb > 0]
        if not len(nb): sz[i] = 10 ** 9; r[me] = 0; continue
        m0 = l[me].mean(0); r[me] = min(nb, key=lambda j: ((l[r == j].mean(0) - m0) ** 2).sum() / min(3, 1 + .2 * (ndi.binary_dilation(me) & (r == j)).sum()))
    return r


def straighten(r, l, scale, H, W, sig=.85):
    """Region map to `scale` with smooth borders: every region's own soft mask, the strongest wins. Anti-aliased by 2x."""
    ids = np.unique(r); ids = ids[ids > 0]; S = 2
    best = np.full((H * S, W * S), -1, np.float32); col = np.zeros((H * S, W * S, 3), np.float32)
    i = ndi.distance_transform_edt(r == 0, return_indices=True)[1]; rr = r[i[0], i[1]]
    for j in ids:
        m = cv2.resize(cv2.GaussianBlur((rr == j).astype(np.float32), (0, 0), sig), (W * S, H * S), interpolation=cv2.INTER_CUBIC)
        q = m > best; best[q] = m[q]; col[q] = np.median(l[r == j], 0)
    return cv2.resize(unlab(col), (W, H), interpolation=cv2.INTER_AREA)


def flat(rgb, mask, scale, opt=None, snowy=False):
    o = dict(k=12, area=14, snow=snowy); o.update(opt or {})
    h, w = mask.shape; H, W = round(h * scale), round(w * scale); l = lab(rgb); base = mask
    if o['snow']:
        fr = frost(rgb, mask); base = mask & ~fr
        l0 = edges_kept(fill(l, base), mask)
    else: l0 = edges_kept(fill(l, mask), mask)
    r = regions(l0, mask, o['k'], o['area'])
    out = straighten(r, l0, scale, H, W)
    if o['snow']:
        d = cv2.GaussianBlur(fr.astype(np.float32), (0, 0), .9)
        solid = cv2.resize(d, (W, H), interpolation=cv2.INTER_CUBIC) > .62
        solid = ndi.binary_opening(solid, iterations=int(scale)); a, n = ndi.label(solid); sz = np.bincount(a.ravel()); sz[0] = 0
        solid = (sz > 10 * scale * scale)[a]; e = cv2.GaussianBlur(solid.astype(np.float32), (0, 0), .7)[..., None]
        out = out * (1 - e) + e * np.array([176, 194, 214.])
    return np.clip(out, 0, 255).astype(np.uint8)


if __name__ == '__main__':
    import os, sys
    from PIL import Image
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import prep as P
    for a in sys.argv[2:]:
        k, *kv = a.split(','); n, t = k.rsplit('_', 1); b = P.box_of(n, t[0], int(t[1:])); o, _ = P.body(n, t[0], int(t[1:]))
        o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), b, 0); m = o[..., 3] > 0
        f = flat(o[..., :3], m, 6, {x.split('=')[0]: int(x.split('=')[1]) for x in kv}, t[0] == 'A')
        big = np.repeat(np.repeat(m, 6, 0), 6, 1); Image.fromarray(np.where(big[..., None], f, np.array([0, 0, 255], np.uint8))).save(sys.argv[1] + '/flat_%s.png' % k)
