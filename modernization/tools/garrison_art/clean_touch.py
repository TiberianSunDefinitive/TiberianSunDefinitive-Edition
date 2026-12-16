"""clean_touch.py [KEY ...]: spot repairs of clean versions after the inspector's list in clean/state.json (wave 3800, owner-5).

Every key starts from superseded/clean_before_touch/<KEY> (made once from clean/<KEY>), so it can be run again. Writes clean/<KEY>/master4x.png and mask.png.
Sources are the same wall beside the spot, or the same Gemini answer the clean version was merged from (N, registered by fit.json) where the merge left a prop in.
Where a pixel differs from fitted/<KEY> the mask says so; everything else is fitted to the pixel. CITY04 corrects its fitted picture too
(four panes; original in superseded/clean_before_touch/fitted/CITY04_T0).
Second pass (owner-6, 2026-12-16; table FN2): CA0005, CA0001, CITY16 and the roof edges of CITY18, 06, 02, 15, 03, 05. It starts from
superseded/clean_before_touch2/<KEY>, which already holds the first pass; a key of FN2 runs only its second pass.
"""
import json, os, shutil, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
G = P.OUT; B = os.path.join(G, 'superseded', 'clean_before_touch')


def load(p): return np.asarray(Image.open(p).convert('RGBA')).astype(np.float32)
def lum(a): return a[..., :3].mean(-1)


def new(key):
    """the Gemini answer on the canvas of the picture"""
    import clean_merge as M
    f = json.load(open(os.path.join(B, key, 'fit.json'))); sub, _, W, H = M.load_new(key, os.path.join(G, 'raw', f['clean']['source']), f['box'])
    return M.reduce(sub, f['clean']['reg'], W, H).astype(np.float32)


def poly(a, *ps):
    """anti-aliased polygon, 0..1"""
    im = Image.new('L', (a.shape[1] * 8, a.shape[0] * 8)); d = ImageDraw.Draw(im)
    for p in ps: d.polygon([(x * 8, y * 8) for x, y in p], fill=255)
    return np.asarray(im.resize((a.shape[1], a.shape[0]), Image.BOX), np.float32) / 255


def mix(a, b, w):
    """b over a with weight w (premultiplied)"""
    w = np.clip(w, 0, 1)[..., None]; al = a[..., 3:] * (1 - w) + b[..., 3:] * w
    c = (a[..., :3] * a[..., 3:] * (1 - w) + b[..., :3] * b[..., 3:] * w) / np.maximum(al, 1e-3)
    return np.where(w > 0, np.dstack([c, al]), a)


def shift(a, dx, dy):
    """picture whose pixel (x,y) is a(x+dx, y+dy); whole or part texels"""
    if float(dx).is_integer() and float(dy).is_integer(): return np.roll(a, (-int(dy), -int(dx)), (0, 1))
    p = a.copy(); p[..., :3] *= a[..., 3:] / 255
    p = np.stack([ndi.shift(p[..., i], (-dy, -dx), order=1) for i in range(4)], -1); p[..., :3] /= np.maximum(p[..., 3:] / 255, 1e-3); return p


def specks(a, n=60, box=None):
    """loose crumbs under n texels become empty"""
    l, _ = ndi.label(a[..., 3] > 4, np.ones((3, 3))); z = np.bincount(l.ravel()); z[0] = 10 ** 9; q = (z < n)[l]
    if box: r = np.zeros_like(q); r[box[1]:box[3], box[0]:box[2]] = 1; q &= r
    a = a.copy(); a[q] = 0; return a


def level(a, w, target, size):
    """takes the local level (median, so steps and cracks stay sharp) out of the wall and puts the plain level in; the grain stays"""
    med = np.stack([ndi.median_filter(a[..., i], size) for i in range(3)], -1)
    b = a.copy(); b[..., :3] = np.clip(a[..., :3] - med + target, 0, 255); return mix(a, b, w)


def panes(a, w, areas):
    """Black panes: yellow-brown flakes, ragged corners and olive clouds -> the sprite's dark olive. areas: (polygon, slope of its sills).
    Each black field is squared up to its own parallelogram (frames outside it, with the tan line on the right of a post, are not touched)."""
    L = lum(a); r, b = a[..., 0], a[..., 2]; yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]; inside = np.zeros(L.shape)
    for pts, k in areas:
        black = ndi.binary_opening((L < 34) & (poly(a, pts) > .5) & (a[..., 3] > 250), iterations=1); l, n = ndi.label(black)
        for c in range(1, n + 1):
            y, x = np.nonzero(l == c)
            if len(x) < 45: continue
            v = y - k * x; u0, u1 = np.percentile(x, [1, 99]); v0, v1 = np.percentile(v, [1, 99])
            if u1 - u0 < 5 or u1 - u0 > 24: print('  field left alone', int(u0), int(u1), int(y.min())); continue
            V = yy - k * xx; e = np.minimum(np.minimum(xx - u0, u1 - xx), np.minimum(V - v0, v1 - V))
            inside = np.maximum(inside, np.clip(e + 1, 0, 1) * (poly(a, pts) > .5))
    q = (inside > 0) & (L > 9) & (r > 1.18 * b) & (w > 0)
    t = np.array([28, 24, 8.]) * np.clip(.35 + .4 * L / 60, 0, .8)[..., None] * np.clip(L / 24, 0, 1)[..., None]
    i = inside[..., None]; n = a[..., :3] * (1 - i) + np.minimum(a[..., :3], t) * i; a = a.copy(); a[q, :3] = n[q]; return a


# ---------------------------------------------------------------- one function per key: (picture, fitted, mask) -> picture
def city02(a, f, m):
    o = a.copy()
    a = mix(a, shift(o, -14, -8), poly(a, [(236, 300), (247, 300), (247, 314.5), (236, 308.7)]))         # hook 1
    a = mix(a, shift(o, -13, -7), poly(a, [(272, 317), (284, 320), (284, 331), (272, 326.5)]))         # hook 2
    k = np.clip(np.minimum((np.arange(a.shape[1]) - 250) / 6, (278 - np.arange(a.shape[1])) / 6), 0, 1)
    a = mix(a, shift(o, -26, -14), k * poly(a, [(250, 362.5), (278, 377.5), (278, 396), (250, 381)]))          # scab
    # seventh ribbon: the one above, let into the plinth column by column, cut by a rim that follows the foot
    x = np.arange(446, 527); L = lum(o); top, bot, foot = [], [], []
    for c in x:
        col = L[:, c]; al = o[:, c, 3]; fy = np.nonzero(al > 128)[0].max() + 1
        y = fy - 1                                           # up from the foot: plinth, pale lip, dark ribbon, next band
        while col[y - 3:y].mean() > 26: y -= 1
        b0 = y
        while col[y - 3:y].mean() < 30: y -= 1
        top.append(y - 2); bot.append(b0); foot.append(fy)
    fit = lambda v: np.polyval(np.polyfit(x[4:], np.array(v[4:], float), 3), x)
    top, bot, foot = fit(top), fit(bot), fit(foot); D = 25.5
    for c, t, b, e in zip(x, top, bot, foot):
        if c < 448: continue
        rim = e - 5 - 11 * (max(0, c - 452) / 60) ** 2; t2 = t + D
        if rim - t2 < .4: continue
        ys = np.arange(int(t2) - 3, int(e) + 1); col = o[:, c, :3]; up = np.stack([ndi.map_coordinates(col[:, i], [ys - D], order=1) for i in range(3)], -1)
        low = np.stack([ndi.map_coordinates(col[:, i], [ys - rim + b], order=1) for i in range(3)], -1)       # lip of the band below the ribbon
        k = np.clip(ys + .5 - rim + 1.5, 0, 1)[:, None]; v = up * (1 - k) + low * k
        w = np.clip(ys + .5 - (t2 - 2), 0, 1) * np.clip(rim + 3.5 - ys, 0, 1) * min(1, (rim - t2) / 2.5); w = w[:, None]
        a[ys, c, :3] = a[ys, c, :3] * (1 - w) + v * w
    return specks(a, 60, (330, 465, 470, 500))


PANE4 = [[(248, 366), (259.5, 372), (259.5, 411), (248, 405)], [(264, 374.5), (275.5, 380.5), (275.5, 419.5), (264, 413.5)],
         [(280, 383), (291.5, 388.5), (291.5, 427), (280, 421.5)], [(295.5, 390.5), (307.5, 396.5), (307.5, 435.5), (295.5, 429)]]


def city04(a, f, m):
    n = new('CITY04_T0'); w = poly(a, *PANE4)
    a = mix(a, n, w)
    g = f.copy(); same = (np.abs(f - load(os.path.join(B, 'CITY04_T0', 'master4x.png'))).max(-1) <= 10)       # what banner and plate leave open
    same = ndi.binary_opening(same, iterations=1); g = mix(f, n, w * same)
    city04.fitted = g
    # basin: everything under the pale rim goes, two texels of dark lower edge
    rim = [(340, 530), (361.5, 530), (361.5, 541), (365, 546.5), (374, 550), (388, 553.2), (402, 554.8), (416, 554), (430, 551), (441, 547.2), (449, 542.3), (456, 536)]
    cut = poly(a, rim + [(456, 575), (340, 575)]); dark = poly(a, [(x, y - 2.2) for x, y in rim[2:12]] + rim[2:12][::-1])
    a[..., :3] *= 1 - .55 * dark[..., None]
    a[..., 3] *= 1 - cut; a[a[..., 3] < 1] = 0; return a


def city06(a, f, m):
    o = a.copy(); H, W = a.shape[:2]; yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    wall = np.median(o[342:350, 350:385, :3].reshape(-1, 3), 0)
    # right of the joint: one tone down to the foot; tall thin window beside the joint (smear), square one in the open wall
    a = level(a, poly(a, [(343, 353), (362, 353), (362, 470), (343, 470)]), wall, (21, 3))
    a = level(a, poly(a, [(362, 353), (421, 356), (421, 470), (362, 470)]) , wall, (13, 13))
    a = level(a, poly(a, [(404, 403), (421, 403), (421, 435), (404, 435)]), wall, (6, 6))                  # white cloud
    side = np.median(o[320:348, 331:338, :3].reshape(-1, 3), 0); white = np.median(o[404:420, 306:326, :3].reshape(-1, 3), 0)
    a = level(a, poly(a, [(330, 353), (338.6, 353), (338.6, 470), (330, 470)]), side, (21, 3))
    foot = poly(a, [(303, 434), (330, 434), (330, 470), (303, 470)])
    d = a.copy(); d[432:466, 303:330, :3] = np.concatenate([o[352:366, 303:330, :3], o[352:366, 303:330, :3][::-1], o[352:358, 303:330, :3]])      # plain wall between two slots above
    a = mix(a, d, foot)
    # even grey strip beside the joint, from the cross joint at y 351 down
    band = poly(a, [(341.5, 351.5), (349.5, 351.5), (349.5, 470), (341.5, 470)])[..., None]; deep = np.clip((yy - 349) / 34, .3, 1)[..., None]          # lighter where it begins under the cross joint, as in the sprite
    a[..., :3] *= 1 - band * deep * (1 - np.array([.70, .70, .73]))
    q = band * .6; a[..., :3] = a[..., :3] * (1 - q) + lum(a)[..., None] * q * np.array([.99, .99, 1.02])
    j = o[300:345, 338:343, :3].mean(0); s = poly(a, [(339, 353), (342, 353), (342, 470), (339, 470)])[..., None]          # the joint itself, straight
    line = a.copy(); line[353:470, 338:343, :3] = j; a = mix(a, line, s[..., 0])
    a[..., 3] = o[..., 3]; return a


def city07(a, f, m):
    n = new('CITY07_T0'); o = a.copy()
    a = mix(a, n, poly(a, [(343, 474), (343, 468.5), (366, 480.2), (366, 474), (371, 476), (371, 483), (385, 490), (385, 515), (343, 515)]))        # foot line and ground
    a = mix(a, shift(n, 10.5, 5.2), poly(a, [(371, 474), (376, 471), (381.8, 474), (381.8, 490), (371, 484)]))                                         # lower part of the pane: the next pane
    return specks(a, 60, (340, 470, 400, 520))


def city13(a, f, m):
    n = new('CITY13_T0'); o = a.copy()
    a = mix(a, n, poly(a, [(150, 366), (181, 366), (181, 400), (150, 400)]))
    a = mix(a, shift(o, 0, -33), poly(a, [(206, 353), (218.5, 353), (218.5, 366), (206, 366)]))                          # blue smudge: the same pane one floor up
    a = mix(a, shift(a, -20, -3), poly(a, [(222.5, 359), (235, 359), (235, 371.4), (222.5, 371.4)]))                # crumb: glass of the next pane
    # the foot band in the tone of the band above
    x = np.arange(163, 242); y = []
    for c in x:
        col = lum(a)[:, c]; q = [r for r in range(356, 382) if col[r] > 80]; y.append(q[0] if q else np.nan)
    y = np.array(y, float); g = ~np.isnan(y); p = np.polyfit(x[g], y[g], 3)
    for _ in range(4): r = np.abs(np.polyval(p, x) - np.nan_to_num(y, nan=999)); k = r < 2; p = np.polyfit(x[k], y[k], 3)
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]; t = yy + .5 - (np.polyval(p, xx) - 1)
    s = np.where((t > 0) & (xx >= 162) & (xx < 241) & (yy < 396), np.clip(.76 - .13 * (t - 4) / 2, .63, .76), 1.)
    a[..., :3] *= s[..., None]; return a


def city15(a, f, m):
    n = new('CITY15_T0')
    b = poly(a, [(186.5, 230), (205, 236), (205, 222), (236, 222), (257, 238), (257, 286), (240, 286), (236, 270), (206, 254), (206, 268), (186.5, 266)])
    a = tone(a, n, b)
    a = tone(a, n, poly(a, [(355.5, 304), (363, 304), (368, 308), (374, 311), (374, 326), (366, 326), (355.5, 320)]))
    k = poly(a, [(520, 436), (577, 436), (577, 466), (520, 466)]); return mix(a, f, k)


def tone(a, n, w):
    """n into a, its overall tone led to that of a round the edge"""
    q = ndi.binary_dilation(w > 0, iterations=5) & (w == 0) & (a[..., 3] > 250) & (n[..., 3] > 250) & (np.abs(lum(a) - lum(n)) < 30)
    d = np.median(a[q][:, :3] - n[q][:, :3], 0); n = n.copy(); n[..., :3] = np.clip(n[..., :3] + d, 0, 255); return mix(a, n, w)


def city17(a, f, m):
    # lower step of the pavement, from the garrisoned picture; the joint direction is 2 to the right, 1 down
    X = np.arange(a.shape[1])[None, :]; line = lambda x: 515.3 + .5155 * (x - 212)          # lower edge of the upper step, the same in both pictures
    one = np.ones(a.shape[:2])
    strip = mix(f, shift(f, -19, -9.8), np.clip((X - 229) / 7, 0, 1) * (X < 256) * one)                  # behind the girder
    strip = mix(strip, shift(f, 24, 12.37), np.clip((214 - X) / 4, 0, 1) * one)                              # behind the sandbags
    a = mix(a, strip, poly(a, [(185, line(185)), (256, line(256)), (256, line(256) + 15.2), (185, line(185) + 15.2)]))
    return panes(a, m, [([(183, 442), (326, 512), (326, 560), (183, 490)], .49), ([(337, 513), (377, 494), (377, 538), (337, 558)], -.5), ([(380, 542), (692, 542), (692, 587), (380, 587)], 0.)])


def city18(a, f, m):
    # pillars run straight down to a corner: pillar from above, the foot carried on from beside it along the foot line
    o = a.copy(); H, W = a.shape[:2]; edge = lambda x: np.nonzero(o[:, int(x), 3] > 128)[0].max() + 1.
    def line(x0, x1):
        x = np.arange(x0, x1); p = np.polyfit(x + .5, [edge(c) for c in x], 1); return lambda v: np.polyval(p, v)
    L1, R1, R2 = line(186, 300), line(340, 405), line(660, 770)
    def corner(a, x0, x1, p0, p1, ln, src, d, dy, up, side=None):
        # x0..x1 columns of the foot, p0..p1 of the pillar, ln foot line, src picture moved by (d, dy), up rows for the pillar, side row whose alpha gives the outer edge
        pil = shift(a, 0, -up); ft = shift(src, d, dy)
        if side: ft[..., 3] *= o[side, :, 3][None] / 255; pil = np.where((np.arange(H)[:, None, None] > side), pil, a)
        a = mix(a, pil, poly(a, [(p0, ln(p0) - 18), (p1, ln(p1) - 18), (p1, ln(p1) - 4.2), (p0, ln(p0) - 4.2)]))
        return mix(a, ft, poly(a, [(x0, ln(x0) - 4.2), (x1, ln(x1) - 4.2), (x1, ln(x1) + 8), (x0, ln(x0) + 8)]))
    s = lambda l, d: l(d) - l(0)
    a = corner(a, 160, 182, 160, 173, L1, o, 18, s(L1, 18), 12, 505)
    a = corner(a, 305, 319.5, 312.5, 319.5, L1, o, -16, s(L1, -16), 14)
    a = corner(a, 319.5, 335, 319.5, 327, R1, o, 17, s(R1, 17), 14)
    L2 = lambda x: L1(x - 152) + R2(471.5) - L1(319.5)                                       # second front corner: left foot from the first
    a = corner(a, 461, 471.5, 464.5, 471.5, L2, a.copy(), -152, L1(319.5) - R2(471.5), 14)
    a = corner(a, 471.5, 488, 471.5, 478.5, R2, o, 18, s(R2, 18), 14)
    a = corner(a, 773, 797, 786, 797, R2, o, -20, s(R2, -20), 12, 405)
    return panes(a, m, [([(172, 484), (313, 555), (313, 600), (172, 528)], .505), ([(326, 553), (418, 508), (418, 556), (326, 600)], -.505),
                        ([(447, 520), (464, 530), (464, 580), (447, 570)], .505), ([(478, 532), (786, 378), (786, 428), (478, 580)], -.505)])


FN = {'CITY%s_T0' % k: v for k, v in (('02', city02), ('04', city04), ('06', city06), ('07', city07), ('13', city13), ('15', city15), ('17', city17), ('18', city18))}

# ---------------------------------------------------------------- second pass (owner-6)
B2 = os.path.join(G, 'superseded', 'clean_before_touch2')


def grid(a): yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]].astype(np.float32); return xx, yy


def pull(a, x, y):
    """a read at (x, y) index coordinates, premultiplied"""
    p = a.copy(); p[..., :3] *= a[..., 3:] / 255
    o = np.stack([ndi.map_coordinates(p[..., i], [y, x], order=1, mode='nearest') for i in range(4)], -1)
    o[..., :3] /= np.maximum(o[..., 3:] / 255, 1e-3); return o


class Edge:
    """A straight piece of the former house-colour line: columns x0..x1, centre y0..y1. t = rows below the centre."""
    def __init__(s, a, x0, y0, x1, y1, end=(0, 0)):
        s.x, s.y = grid(a); s.t = s.y + .5 - (y0 + (y1 - y0) * (s.x + .5 - x0) / (x1 - x0)); s.k = (y1 - y0) / (x1 - x0); s.on = (s.x >= x0 - end[0]) & (s.x < x1 + end[1])

    def w(s, t0, t1, soft=.7): return np.clip(np.minimum(s.t - t0, t1 - s.t) / soft + .5, 0, 1) * s.on
    def at(s, a, d): return pull(a, s.x, s.y + d)                                # same column, d rows further down

    def mean(s, a, t, r=6):
        """colour of row t of the piece, led softly along it"""
        xs = s.x[0]; m = s.on[0]; X = xs[m]; ys = np.array([np.interp(t, s.t[:, int(c)], s.y[:, int(c)]) for c in X]); n = len(X)
        c = np.stack([ndi.gaussian_filter1d(ndi.map_coordinates(a[..., i], [ys, X], order=1), r, mode='nearest') for i in range(3)], -1)
        o = np.zeros((a.shape[1], 3), np.float32); o[X.astype(int)] = c; return o[None]

    def heal(s, a, t0, t1, d, ta, tb, soft=.7):
        """rows t0..t1 become the plain material: grain from d rows below, level led from row ta to row tb"""
        g = s.at(a, d); k = np.clip((s.t - ta) / (tb - ta), 0, 1)[..., None]
        u = s.at(a, d); lo = np.stack([ndi.gaussian_filter(u[..., i], (.1, 4)) for i in range(3)], -1)
        g[..., :3] = np.clip(s.mean(a, ta) * (1 - k) + s.mean(a, tb) * k + np.clip(u[..., :3] - lo, -8, 8), 0, 255); return mix(a, g, s.w(t0, t1, soft))

    def gain(s, a, t0, t1, g, soft=.7):
        w = s.w(t0, t1, soft)[..., None]; b = a.copy(); b[..., :3] = a[..., :3] * (1 - w) + np.clip(a[..., :3] * np.array(g, np.float32), 0, 255) * w; return b


def edge18(a, f, m):
    # the cornice is one plain surface in the sprite: pale to ochre on the left, ochre-brown on the others
    o = a.copy()
    for p, e in (((165, 239.01, 320, 315.98), (-4, 0)), ((320, 315.97, 416, 268.18), (0, 0)), ((416, 267.8, 471, 295.2), (0, 0)), ((471, 295.8, 795, 134.42), (0, -4))):
        E = Edge(a, *p, end=e); a = E.heal(a, -5.2, 4.8, 10.5, -6.3, 6)
    # the rounded ends of the cornice: their own ochre from further down
    for x0, x1, y0, y1, r0, r1 in ((163, 169, 237, 248, 248, 253), (791, 797, 132, 146, 146, 151)):
        c = o.copy(); c[y0:y1, x0:x1] = np.median(o[r0:r1, x0:x1], 0)[None]; a = mix(a, c, box(a, x0, y0, x1, y1))
    return a


def edge06(a, f, m):
    # left face keeps its blue-grey band (as the next bands down); the others are a dark rim under the grey lip
    a = Edge(a, 192, 189.63, 273, 230.1, (1, 0)).gain(a, -5, 8, (.88, .91, 1.0))
    a = Edge(a, 273, 230.6, 345.5, 195.3).gain(a, -5.0, 4.8, (.47, .47, .47))
    E = Edge(a, 345.5, 195.3, 471.5, 258.3); a = E.gain(a, -5.7, 4.8, (.235, .235, .24))
    E = Edge(a, 471.5, 258.2, 543, 222.94, (0, 2)); a = E.gain(a, -4.7, 4.8, (.36, .36, .37)); a = E.gain(a, 6.4, 8.8, (.70, .70, .70))
    return a


def edge02(a, f, m):
    # the sprite has a dark joint at the foot of the roof block, olive-black on the left
    E = Edge(a, 217, 202.94, 312, 250.97, (1, 0)); a = E.gain(a, -7.6, -2.6, (.72, .70, .62)); a = E.gain(a, -2.6, 3.1, (.17, .16, .085)); a = E.gain(a, 3.1, 7, (.74, .74, .74))
    a = Edge(a, 312, 251.3, 430, 190.8).gain(a, -2.6, 3.1, (.42, .44, .45))
    a = Edge(a, 430, 190.45, 443.5, 197.1).gain(a, -2.6, 3.3, (.2, .2, .2)); a = Edge(a, 443.5, 196.4, 507, 163.76, (0, 1)).gain(a, -2.8, 3.3, (.24, .24, .235))
    # curved rim: plain wall up to the coping. Line centre from the accent plane, rows counted along the normal
    ac = np.asarray(Image.open(os.path.join(G, 'fitted', 'CITY02_T0', 'accent4x.png')).convert('L')).astype(np.float32); x, y = grid(a)
    q = (ac > 60) & (x >= 359) & (y < 256) & (y >= 120) & (y > 250 - (x - 361) * .62 - 60) ; l, n = ndi.label(q, np.ones((3, 3))); z = np.bincount(l.ravel()); z[0] = 0; q = l == z.argmax()
    c = q & (ndi.distance_transform_edt(q) >= np.minimum(2.2, ndi.maximum_filter(ndi.distance_transform_edt(q), 7) - .3)); py, px = np.nonzero(c)
    s = px - py * 1.; o = np.argsort(s); s, px, py = s[o], px[o].astype(float), py[o].astype(float); u = np.linspace(s.min(), s.max(), 900)
    cx, cy = (ndi.gaussian_filter1d(np.interp(u, np.unique(s), [v[s == k].mean() for k in np.unique(s)]), 14, mode='nearest') for v in (px, py))
    from scipy.spatial import cKDTree
    d, i = cKDTree(np.stack([cx, cy], 1)).query(np.stack([x.ravel(), y.ravel()], 1)); i = i.reshape(x.shape)
    tx, ty = np.gradient(cx), np.gradient(cy); L = np.hypot(tx, ty); nx, ny = (-ty / L)[i], (tx / L)[i]; nx, ny = np.where(ny < 0, -nx, nx), np.where(ny < 0, -ny, ny)
    t = (x - cx[i]) * nx + (y - cy[i]) * ny; far = np.abs((x - cx[i]) * ny - (y - cy[i]) * nx) > np.where(x < 370, 5, 1.5)
    half = np.interp(u, np.unique(s), [ndi.distance_transform_edt(q)[py[s == k].astype(int), px[s == k].astype(int)].max() for k in np.unique(s)]); half = ndi.gaussian_filter1d(half, 14, mode='nearest')[i] + .9
    w = np.clip(np.minimum(t + half, half + 1.2 - t) / .7 + .5, 0, 1) * ~far * (x >= 361)
    D = 2 * (half + 1); n = np.clip((x - 450) / 60, 0, 1)                                          # straight down on the left, so rust runs and the joint go on
    src = pull(a, x + nx * D * n, y + D * (ny * n + (1 - n) / np.maximum(ny, .5))); src[..., 3] = a[..., 3]
    k = np.clip((y - 150) / 22, 0, 1); a = mix(a, src, w * k); e = half + 1.6 - t; s = pull(a, x + nx * e, y + ny * e)
    dark = a.copy(); dark[..., :3] *= .72; s = np.where(((s[..., 3] > 250) & (x < 557))[..., None], s, dark); s[..., 3] = a[..., 3]; return mix(a, s, w * (1 - k))     # far right: no room below, the wall right at the line


def whole(a, b): return np.where(a[..., 3:] > 200, a, b)


def edge15(a, f, m):
    # the dark coping meets the plaster directly
    E = Edge(a, 166, 163.15, 443, 301.54, (3, 0)); cop, wall = whole(E.at(a, -4), pull(a, E.x + 8, E.y)), pull(a, E.x, E.y - E.t + 3.8 + E.t * .35)
    g = mix(cop, wall, np.clip((E.t + .3) / .9 + .5, 0, 1)); g[..., 3] = a[..., 3]; a = mix(a, g, E.w(-3, 2.5))
    E = Edge(a, 443, 302.75, 618, 215.08, (0, 3)); cop, wall = whole(E.at(a, -4.6), pull(a, E.x - 10, E.y)), E.at(a, 5.5)
    lamp = (E.x > 552) & (E.x < 592) & (E.t > 1); side = pull(a, E.x - 39, E.y + 5.5 - 39 * E.k); wall = np.where(((E.x > 548) & (E.x < 596))[..., None], side, wall)
    g = mix(cop, wall, np.clip((E.t + .3) / .9 + .5, 0, 1)); g[..., 3] = a[..., 3]
    post = sum(box(a, u, 0, v, a.shape[0]) for u, v in ((469, 476), (484, 493), (500, 508))) > .5                   # rusty posts run up to the coping
    g = np.where(post[..., None], mix(cop, E.at(a, 12), np.clip((E.t + .3) / .9 + .5, 0, 1)), g)
    blue = ndi.binary_dilation((a[..., 2] > a[..., 0] + 14) & lamp, iterations=1)                                  # the lamp's panel stands in front
    return mix(a, g, np.where(post, E.w(-3.9, 11), E.w(-3.9, 4.2)) * ~blue)


def edge03(a, f, m):
    # left: rust-brown line between two dark ones, broken where the sprite has it broken; right: dark grey
    E = Edge(a, 168, 123.05, 456, 267.2, (1, 0)); sp = sprite('CITY03_T0'); L = lum(a); rel = np.clip(L / 168, .85, 1.12)[..., None]
    X = np.arange(168, 456); pr = np.zeros(a.shape[1]); col = np.zeros((a.shape[1], 3))
    for c in X:
        y = int(round(123.05 + (c - 168) * E.k)); v = sp[max(0, y - 7):y + 8, c, :3]; j = (v[:, 0] - v[:, 2]).argmax(); pr[c] = v[j, 0] - v[j, 2]; col[c] = v[j]
    keep = np.clip((ndi.gaussian_filter1d(pr, 2.5) - 22) / 14, 0, 1); tone3 = np.stack([ndi.gaussian_filter1d(col[:, i], 3) for i in range(3)], -1)
    rust = tone3 * keep[:, None] + np.array([52, 47, 34.]) * (1 - keep[:, None]); T = E.t[..., None]
    def step(t): return np.clip((T - t) / .8 + .5, 0, 1)
    c = np.array([48, 41, 28.]) * (1 - step(-2.5)) + step(-2.5) * (rust[None] * (1 - step(1.5)) + step(1.5) * (np.array([76, 75, 73.]) * (1 - step(3.4)) + step(3.4) * np.array([44, 43, 41.])))
    g = a.copy(); g[..., :3] = np.clip(c * rel, 0, 255); a = mix(a, g, E.w(-4.7, 4.8))
    E = Edge(a, 456, 266.6, 567, 210.82, (0, 2)); return E.gain(a, -4.2, 5, (.50, .51, .51))


def sprite(key):
    f = json.load(open(os.path.join(G, 'fitted', key, 'fit.json'))); o, _ = P.body(f['name'], f['th'], f['frame'])
    return P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0).repeat(4, 0).repeat(4, 1).astype(np.float32)


def edge05(a, f, m):
    # no lip: the black ledge ends on the wall, pillars and recesses run up to it
    for p, e in (((168, 229.23, 391, 340.4), (2, 0)), ((391, 339.9, 543, 264.12), (0, 2))):
        E = Edge(a, *p, end=e); up = pull(a, E.x, E.y - E.t + 7.2 + (E.t + 5) * .35); ink = a.copy(); ink[..., :3] = 1
        out = E.at(a, 8)[..., 3]; g = mix(ink, up, np.clip((E.t + 4.6) / 1.2 + .5, 0, 1)); g[..., 3] = np.where(E.t > -4.6, np.minimum(a[..., 3], out), a[..., 3]); a = mix(a, g, E.w(-7, 6.6))
    return a


def box(a, x0, y0, x1, y1): return poly(a, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)])


def city16(a, f, m):
    w = box(a, 327, 322, 351, 339); a = mix(a, shift(a, 0, 17), np.clip(w * 1., 0, 1))
    l, _ = ndi.label(a[..., 3] > 4, np.ones((3, 3))); big = np.bincount(l.ravel())[1:].argmax() + 1; q = (l != big) & (box(a, 338, 432, 358, 448) > .5); a[q] = 0; return a


def ca0005(a, f, m):
    a = mix(a, f, box(a, 342, 18, 411, 58))                                                                        # roof rail: nothing stood there
    # boards under the corner: plain underside, the middle value of x 288..300 led along the foot line
    x, y = grid(a); o = a.copy(); w = poly(a, [(263, 166), (272, 156.8), (288, 148.8), (288, 176), (263, 180)])
    st = np.stack([pull(o, np.full_like(x, c), y + (x - c) * .5) for c in range(288, 301)]); med = np.median(st, 0); med[..., :3] += (np.random.RandomState(3).rand(*x.shape)[..., None] - .5) * 5
    a = mix(a, med, w)
    # right post: what is left of the thin one and of the sandbag goes, then the garrisoned post
    o = a.copy(); a = mix(a, shift(o, -6, 3), box(a, 360, 90, 364, 142)); a = mix(a, shift(o, 5, -2.5), box(a, 367, 92, 370, 142))
    a[131:142, 358:364] = 0; a[126:142, 367:372] = 0
    a = mix(a, f, box(a, 364, 87, 367, 140))
    # left post
    a[142:160, 328:333] = 0; a[140:160, 336:343] = 0
    low = shift(f, 0, -14); a = mix(a, f, box(a, 333, 101, 337, 139)); a[139:158, 333:337] = 0
    a = mix(a, low, box(a, 333, 139, 336, 153)); return mix(a, f, box(a, 334, 153, 337, 157))


def ca0001(a, f, m):
    o = a.copy()
    for b in ((420, 87, 433, 98), (522, 140, 533, 152)): a = mix(a, f, box(a, *b))
    # left: post and bars; ground and panel from further along the same foot line
    a = mix(a, shift(o, -7, -3.5), box(a, 186, 204, 191.5, 216)); a = mix(a, shift(o, -7, 2), box(a, 186, 216, 191.5, 222))
    a = mix(a, shift(o, 14, 8), poly(a, [(181, 226), (186, 221), (192, 221), (192, 234), (184, 232)])); a = mix(a, shift(o, 10, 5.3), poly(a, [(191, 219), (201, 219), (201, 226), (195, 229), (194, 234), (191, 234)]))
    a = mix(a, shift(o, 14, 7.5), box(a, 225, 236, 237, 247)); a[242:249, 215:221] = 0
    # front right: bars, then the second thin post of the pair
    a = mix(a, shift(o, 18, -9), poly(a, [(370, 284), (375, 283), (382.2, 287), (382.2, 291.5), (385, 293), (387, 297), (380, 296.5), (378, 293), (370, 290)]))
    a = mix(a, shift(o, -16, 8), poly(a, [(405, 266), (410, 265), (417.5, 268.5), (417.5, 277), (405, 271)])); a = mix(a, shift(a, -8, 4), box(a, 390, 261, 396, 291))
    # right: two posts and bars
    a = mix(a, shift(o, 8, -5), box(a, 469.5, 221, 477.5, 250)); a = mix(a, shift(o, -11, 6.5), poly(a, [(458, 240), (462, 238.5), (470, 242), (470, 250), (464, 250), (458, 246)]))
    a = mix(a, shift(a, -8, 5), poly(a, [(469.5, 240), (477, 236), (477, 239), (469.5, 246)]))
    a = mix(a, shift(o, -13, 6), box(a, 495, 219, 508, 232)); a = mix(a, shift(o, -9, 4.5), box(a, 505.5, 203, 515, 219))
    a[..., 3] *= 1 - poly(a, [(508, 209.3), (515, 205.3), (517, 205.3), (517, 232), (508, 232)]); a[a[..., 3] < 1] = 0
    # roof slope: awning outline and the stain it left
    a = mix(a, shift(o, -8, -6), poly(a, [(389, 226), (399, 220), (401, 224), (394, 229), (397, 234), (393, 235)]))
    w = ndi.gaussian_filter(poly(a, [(410, 212), (420, 209), (424, 218), (422, 227), (410, 231)]), 1.2); return mix(a, shift(a, -18, 6), w)


FN2 = {'CITY18_T0': edge18, 'CITY06_T0': edge06, 'CITY02_T0': edge02, 'CITY15_T0': edge15, 'CITY03_T0': edge03, 'CITY05_T0': edge05, 'CITY16_T0': city16, 'CA0005_T0': ca0005, 'CA0001_T0': ca0001}


def run(key):
    b = os.path.join(B2 if key in FN2 else B, key); c = os.path.join(G, 'clean', key)
    if not os.path.isdir(b): shutil.copytree(c, b)
    fp = os.path.join(G, 'fitted', key); fb = os.path.join(B, 'fitted', key)
    if key == 'CITY04_T0' and not os.path.isdir(fb): shutil.copytree(fp, fb)
    f = load((fb if key == 'CITY04_T0' else fp) + '/master4x.png'); a = load(b + '/master4x.png'); m = np.asarray(Image.open(b + '/mask.png').convert('L')) > 127
    r = (FN2.get(key) or FN[key])(a.copy(), f.copy(), m); u = lambda v: np.clip(np.round(v), 0, 255).astype(np.uint8); r = u(r); r[r[..., 3] == 0] = 0
    if key == 'CITY04_T0': f = u(city04.fitted); f[f[..., 3] == 0] = 0; Image.fromarray(f).save(fp + '/master4x.png')
    diff = (r != u(f)).any(-1); touched = (r != u(a)).any(-1); m2 = np.where(touched, diff, m) | diff
    Image.fromarray(r).save(c + '/master4x.png'); Image.fromarray((m2 * 255).astype(np.uint8)).save(c + '/mask.png')
    print('%s touched %d | mask +%d -%d | different outside the mask %d' % (key, touched.sum(), (m2 & ~m).sum(), (m & ~m2).sum(), (diff & ~m2).sum()))


if __name__ == '__main__':
    for k in sys.argv[1:] or sorted({**FN, **FN2}): run(k)
