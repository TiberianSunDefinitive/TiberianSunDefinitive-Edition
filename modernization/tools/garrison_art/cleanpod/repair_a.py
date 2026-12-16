"""Second pass on the clean CA0002 and CA0004 after the inspection (wave 3800): hull rails that run on from the accepted ones,
beam, blue band and lower panel of CA0004 without the outline of the former banner. Called by ca0002.py and ca0004_ca0006.py."""
from cp_lib import *

def swath(F, path, n0, n1, half=6, seed=1):
    """Continue a rail: its cross-section is measured in the accepted picture along the first leg of the path (x from n0 to n1) and swept along the whole path.
    Returns premultiplied colour, alpha, signed distance."""
    H, W = F.shape[:2]; pm = np.dstack([F[..., :3] * F[..., 3:] / 255, F[..., 3] / 255]); us = np.arange(-half, half + .01, .25)
    (ax, ay), (bx, by) = path[0], path[1]; L = np.hypot(bx - ax, by - ay); d = np.array([bx - ax, by - ay]) / L; n = np.array([-d[1], d[0]]); n = n if n[1] > 0 else -n
    xs = np.linspace(n0, n1, 40); px = xs; py = ay + (xs - ax) * d[1] / d[0]
    prof = np.stack([[np.mean(ni.map_coordinates(pm[..., i], [py + u * n[1] - .5, px + u * n[0] - .5], order=1)) for i in range(4)] for u in us])
    yy, xx = np.mgrid[0:H, 0:W] + .5; best = np.full((H, W), 1e9); sd = np.zeros((H, W))
    fine = ni.zoom(np.array(path, float), (1, 1)); pts = []
    for p, q in zip(fine, fine[1:]): pts += [tuple(p + (q - p) * t) for t in np.linspace(0, 1, 12)[:-1]]
    pts.append(tuple(fine[-1])); pts = np.array(pts); pts[1:-1] = ni.gaussian_filter1d(pts, 3, axis=0, mode='nearest')[1:-1]
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay; L2 = dx * dx + dy * dy
        t = (((xx - ax) * dx + (yy - ay) * dy) / L2).clip(0, 1); ex, ey = xx - ax - t * dx, yy - ay - t * dy; r = np.hypot(ex, ey); k = r < best
        best = np.where(k, r, best); sd = np.where(k, np.sign(ey + 1e-9) * r, sd)
    out = np.stack([np.interp(sd, us, prof[:, i]) for i in range(4)], -1)
    g = ni.gaussian_filter(np.random.default_rng(seed).normal(size=(H, W)), .7); g /= g.std(); out[..., :3] *= (1 + .035 * g)[..., None]
    return out, sd

def rail(o, F, path, n0, n1, lo, hi, where):
    """lo/hi = distance of the inner and outer edge of the rail from its middle; beyond the outer edge nothing is left"""
    r, sd = swath(F, path, n0, n1); w = where * np.clip(sd - lo + .5, 0, 1)
    al = np.where(sd > 0, np.clip(hi - sd + .5, 0, 1), 1.); c = r[..., :3] / np.maximum(r[..., 3:], .05); a = o[..., 3] / 255
    inner = np.where(sd > hi - 1, 1, 0)[..., None]
    c = np.where(inner > 0, np.minimum(c, 62), c)
    n = a * (1 - w) + al * w; o[..., :3] = (o[..., :3] * (a * (1 - w))[..., None] + c * (al * w)[..., None]) / np.maximum(n, 1e-6)[..., None]; o[..., 3] = n * 255

def ca0002(out, F):
    H, W = out.shape[:2]; o = out.astype(float)
    # the inside of the left corner without the stray line: panel and calm rust again
    a = Art('CA0002_T0', (185, 140, 260, 195), 3)
    L = [(190, 148), (236, 150), (249, 186), (218, 176), (200, 166), (190, 158)]
    a.panel(L, (38, 34, 29), (26, 24, 22), (205, 155), (240, 175), 2)
    a.rust(L, 5, 1.2, (80, 55, 36), 2, ((227, 169), 10), .8); a.rust(L, 8, 1.3, (80, 55, 36), 1.6, ((215, 162), 6), .75)
    STRUT = [(-1, (17, 17, 16)), (-.72, (48, 48, 46)), (-.3, (76, 76, 73)), (.1, (60, 60, 58)), (.6, (40, 40, 38)), (1, (14, 14, 13))]
    a.dark([(234, 154), (247, 183)], 6, .6); a.line([(234, 153), (247, 183)], 4.2, STRUT)
    p, al = a.down(); D = np.zeros((H, W, 3)); D[a.y0:a.y0 + a.h, a.x0:a.x0 + a.w] = p / np.maximum(al, 1e-6)[..., None]
    reg = cover(W, H, [(204.5, 161.5), (210, 157), (222, 156), (232, 159.5), (237.5, 163.5), (242, 170.5), (246, 178), (247.6, 183), (247.6, 190), (200, 190)])
    k = reg * (D.sum(-1) > 0); aa = o[..., 3] / 255; na = aa * (1 - k) + k
    o[..., :3] = (o[..., :3] * (aa * (1 - k))[..., None] + D * k[..., None]) / np.maximum(na, 1e-6)[..., None]; o[..., 3] = na * 255
    w = cover(W, H, [(202.2, 150), (247.8, 150), (247.8, 189), (197, 189), (197, 166)])
    rail(o, F, [(194, 155.4), (203, 161.2), (212, 165.6), (247.5, 181)], 195, 202, -3.2, 3.2, w)
    # right corner
    w = cover(W, H, [(468.4, 150), (468.4, 157.5), (476, 168), (440, 182.6), (424.5, 182.6), (424.5, 182), (430, 176), (432, 172), (440, 164), (452, 150)])
    rail(o, F, [(474.5, 153.2), (468, 157), (425.6, 181.4)], 469, 474, -2.3, 2.3, w)
    out[:] = o.round().clip(0, 255).astype('uint8'); out[out[..., 3] < 3] = 0

def ca0004(out, F):
    H, W = out.shape[:2]; o = out.astype(float); rng = np.random.default_rng(6)
    n2 = lambda s, sd: (lambda g: g / g.std())(ni.gaussian_filter(np.random.default_rng(sd).normal(size=(H, W)), s))
    # beam, its shadow line and the blue-grey strip under it: rows between the two stubs
    y0, y1 = 172, 187; lft = F[y0:y1, 207:214, :3].mean(1); rgt = np.median(F[y0:y1, 259:267, :3], 1)
    lft[7:] = lft[7:] * .35 + rgt[7:] * .65
    lft[12:] = lft[10:12].mean(0); rgt[12:] = rgt[10:12].mean(0)
    xs = np.arange(221, 259); grain = n2(.7, 3)
    for x in xs:
        t = np.clip((x - 221) / 37, 0, 1); q = lft * (1 - t) + rgt * t; q = q * (1 + .03 * grain[y0:y1, x])[:, None]
        for j, y in enumerate(range(y0, y1)):
            k = 1. if y < 184 else (187 - y) / 4
            if x < 223 and y < 177: continue
            if x > 256 and y >= 177: continue
            if x < 225 and y >= 178: k *= (x - 220) / 5
            o[y, x, :3] = o[y, x, :3] * (1 - k) + q[j] * k
    # rust of the triangular panel runs a little over the beam at the left, as in the sprite
    yy, xx = np.mgrid[0:H, 0:W]
    f = n2(1.5, 12) + .35 * n2(.6, 13) - (xx - 222) / 11 - (yy - 173) * .28 + 1.1
    m = np.clip(f * 2.2 + .5, 0, 1) * ((xx >= 222) & (xx < 250) & (yy >= 172) & (yy < 176))
    o[..., :3] = o[..., :3] * (1 - .85 * m[..., None]) + np.array((138, 97, 57)) * (1 + .07 * n2(.7, 5))[..., None] * .85 * m[..., None]
    # rust across the former banner edge in the lower panel
    c = n2(2.0, 22) * .55 + n2(.8, 23) * .25 + 1.5 - np.hypot((xx - 255.5) / 7.5, (yy - 191.5) / 6.2) * 1.5
    m = np.clip(c * 2.5 + .5, 0, 1) * cover(W, H, [(240, 183), (264.5, 183), (262, 187), (254.4, 199), (240, 200)])
    col = np.array((82, 57, 37)) * (1 + .09 * n2(.8, 24) + .06 * n2(2.2, 25))[..., None]
    o[..., :3] = o[..., :3] * (1 - .9 * m[..., None]) + col * .9 * m[..., None]
    # blue band: lower half and dark edge from the same band further down and further up
    S2 = -.51; pm = F[..., :3]
    mid = lambda x: 160.2 + (x - 218.5) * S2
    for x in range(220, 239):
        for y in range(144, 168):
            r = y - mid(x)
            if not (-3.6 if 222 < x < 230 else -1.5) <= r <= 6.2: continue
            def src(dx): return np.array([ni.map_coordinates(pm[..., i], [[y + dx * S2], [x + dx]], order=1)[0] for i in range(3)])
            t = np.clip((x - 224.5) / 3, 0, 1); q = src(-10) * (1 - t) + (src(11) if x < 232 else src(6)) * t
            if 231 < x and r < 2.6: continue                      # the bolt itself stays
            k = min(1, (x - 219) / 2, (239 - x) / 3) * min(1, r + (4.6 if 222 < x < 230 else 2.5)) * min(1, (7 - r) / 2); o[y, x, :3] = o[y, x, :3] * (1 - k) + q * k
    out[:] = o.round().clip(0, 255).astype('uint8')
