"""plan_guide.py KEY ...: input sheet s_<KEY> for the redraw from a hand-set block plan: an untextured 3D viewport, not a picture.

Every plane of the 1999 sprite is one polygon with one tone (the median of the sprite's own pixels in it, frost left out), hard edges,
no gradient, no grain. Board, shingle and coursing directions are thin ruled lines. Props come from the drawn art, but only
the house colour and what the plan names in `props`. Why: README.md, "Source fix".

Plan (plans.py): coordinates are pixels of the sprite's crop enlarged 8x (--sprite writes it); the list is drawn in order:
  ('p', tone, pts[, rows])     polygon; rows = (n, A, B[, m, other]): n courses from edge A (x0,y0,x1,y1) to edge B, with
                               m staggered joints in each; other = a tone for one stone in six, or a number 0..1: every piece
                               gets its own flat tone, that share of the way to the sprite's colour under it (weathering without clouds)
  ('l', tone, width, pts)      line
  ('c', tone, x0, x1, y0, y1, ry, rows)   upright cylinder, 20 flat facets
  ('d', cx, cy, rx, ry, h, meridians, rings)  metal dome of flat panels
  ('s', pts, width, icicles)   snow edge with icicles at the given (x, length): as thick as the sprite's frost there, broken where it has none; icicles None = drift at a wall's foot
  ('f', tone, x0, y0, x1, y1, w)          broken board end to end, ragged
  ('r', x0, y0, x1, y1, n, length)   rust: n thin hard streaks hanging from the line (x0, y0)-(x1, y1)
  ('x', tone, pts)             as 'p' with a broken edge: chips, holes, crumbling
  ('b', tone, pts)             as 'p' with rounded corners: trodden ground, snow fields
  ('e', tone, cx, cy, rx, ry)  ellipse
tone: None = from the sprite, a number = that times the sprite's, or (r, g, b)
"""
import json, os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
from flat_guide import frost
from plans import PLANS
import plates as PL
SNOW, SHADE = (188, 203, 220), (118, 138, 164)
INP = os.path.join(P.OUT, 'inputs')


def sprite(key):
    n, t = key.rsplit('_', 1); th, fr = t[0], int(t[1:]); box = P.box_of(n, th, fr); b, _ = P.body(n, th, fr)
    o = P.crop(b, (b.shape[1] // 2, b.shape[0] // 2), box, 0); ys, xs = np.nonzero(o[..., 3])
    return n, th, fr, box, o, max(0, xs.min() - 2), ys.min() - 2


def soft(p, closed, n=3):
    """Chaikin: corners cut until the outline is a smooth curve."""
    for _ in range(n):
        a, b = (p, np.roll(p, -1, 0)) if closed else (p[:-1], p[1:]); q = np.empty((2 * len(a), 2)); q[::2] = .75 * a + .25 * b; q[1::2] = .25 * a + .75 * b
        p = q if closed else np.r_[p[:1], q, p[-1:]]
    return p


def rough(p, step=7, amp=3.4):
    """A broken edge: every side cut up and each point moved a little."""
    p = np.array(p, float).reshape(-1, 2); rng = np.random.default_rng(int(p.sum())); o = []
    for a, b in zip(p, np.roll(p, -1, 0)):
        n = max(1, int(np.hypot(*(b - a)) / step)); o += [a + (b - a) * i / n + rng.uniform(-amp, amp, 2) * (i > 0 or .4) for i in range(n)]
    return np.array(o)


class Draw:
    def __init__(s, o, x0, y0, scale, w, h, snowy, SS=3):
        s.k = scale * SS / 8; s.off = np.array([x0, y0]) * 8; s.SS = SS; s.o = o; s.w, s.h = w, h
        s.im = np.zeros((h * SS, w * SS, 3), np.float32); s.a = np.zeros((h * SS, w * SS), np.float32)
        s.id = np.zeros((h * SS, w * SS), np.int32); s.piece = np.zeros((h * SS, w * SS), np.int32); s.np = 0; s.n = 0      # which plane a point belongs to, for match_tone.py
        s.good = o[..., 3] > 0; s.fz = frost(o[..., :3], s.good) if snowy else s.good & False; s.kind = {}
        s.good = s.good & ~s.fz
        g = s.good & (o[..., :3].max(-1) > 34); W = ndi.gaussian_filter(g.astype(np.float32), .8)          # the sprite without its dither, frost and openings
        s.smooth = np.dstack([ndi.gaussian_filter(o[..., i] * g.astype(np.float32), .8) for i in range(3)]) / np.maximum(W, .05)[..., None]; s.known = W > .25

    def px(s, pts): return ((np.asarray(pts, float).reshape(-1, 2) + s.off) * s.k)

    def tone(s, t, pts):
        if isinstance(t, tuple): return np.array(t, float)
        m = np.zeros(s.o.shape[:2], np.uint8); cv2.fillPoly(m, [np.round((np.asarray(pts, float).reshape(-1, 2) + s.off) / 8 - .5).astype(int)], 1)
        q = (m > 0) & s.good; q = q if q.sum() > 3 else s.good
        return s.o[..., :3][q].astype(float).mean(0) * .5 + np.median(s.o[..., :3][q], 0) * .5 if t is None else s.tone(None, pts) * t

    def fill(s, c, pts):
        p = [np.round(s.px(pts) * 16).astype(int)]
        cv2.fillPoly(s.piece, p, s.np, cv2.LINE_8, 4); cv2.fillPoly(s.im, p, tuple(map(float, c)), cv2.LINE_8, 4); cv2.fillPoly(s.a, p, 1., cv2.LINE_8, 4); cv2.fillPoly(s.id, p, s.cur, cv2.LINE_8, 4)

    def line(s, c, wd, pts):
        p = s.px(pts); t = max(1, round(wd * s.k))
        for a, b in zip(p[:-1], p[1:]):
            cv2.line(s.im, tuple(int(v) for v in a * 16), tuple(int(v) for v in b * 16), tuple(map(float, c)), t, cv2.LINE_8, 4)
            cv2.line(s.a, tuple(int(v) for v in a * 16), tuple(int(v) for v in b * 16), 1., t, cv2.LINE_8, 4)
            if not s.cur: cv2.line(s.id, tuple(int(v) for v in a * 16), tuple(int(v) for v in b * 16), 0, t, cv2.LINE_8, 4)

    def rows(s, c, pts, n, A, B, m=0, other=None, wd=1.6, own=None):
        """Ruled lines between two edges, kept inside the polygon."""
        im, a, i0, p0 = s.im.copy(), s.a.copy(), s.id.copy(), s.piece.copy(); s.last = getattr(s, 'top', 0); A, B = np.array(A, float).reshape(2, 2), np.array(B, float).reshape(2, 2)
        at = lambda u, v: (A[0] * (1 - u) + A[1] * u) * (1 - v) + (B[0] * (1 - u) + B[1] * u) * v
        rng = np.random.default_rng(n * 31 + m); share = other if isinstance(other, float) else 0
        marks = []
        for i in range(n if m else 0):
            x = (np.arange(m + 1) + .5 * (i % 2) + (rng.uniform(-.2, .2, m + 1) if other else 0)) / m
            for j in range(m):
                q = [at(x[j], i / n), at(x[j + 1], i / n), at(x[j + 1], (i + 1) / n), at(x[j], (i + 1) / n)]
                if share:
                    s.last += 1; s.np = s.last
                    u = ((np.mean(q, 0) + s.off) / 8 - .5).round().astype(int); u = np.clip(u, 0, [s.o.shape[1] - 1, s.o.shape[0] - 1])
                    if s.known[u[1], u[0]]: s.fill(np.clip(own + (s.smooth[u[1], u[0]] - own) * share, own * .6, own * 1.5 + 8) * rng.uniform(.96, 1.04), q)
                elif other and rng.random() < .17: s.fill(other, q)
                marks.append([q[0], q[3]])
        s.np = 0
        for q in marks: s.line(c, wd, q)
        for i in range(1, n): s.line(c, wd, A + (B - A) * i / n)
        m = np.zeros(s.a.shape, np.uint8); cv2.fillPoly(m, [np.round(s.px(pts) * 16).astype(int)], 1, cv2.LINE_8, 4)
        s.im = np.where(m[..., None] > 0, s.im, im); s.a = np.where(m > 0, s.a, a); s.id = np.where(m > 0, s.id, i0); s.piece = np.where(m > 0, s.piece, p0); s.np = 0; s.top = s.last

    def run(s, items):
        for it in items:
            if it[0] == 'x': it = ('p', it[1], rough(it[2]))
            k = it[0]; s.n += 1; s.kind[s.n] = k; s.cur = s.n if k in 'pbced' else 0
            if k == 'p':
                c = s.tone(it[1], it[2]); s.fill(c, it[2])
                if len(it) > 3: s.rows(c * .70 + 1, it[2], *it[3], own=c)
            elif k == 'r':
                _, x0, y0, x1, y1, n, ln = it; rng = np.random.default_rng(int(x0 + y0))
                for t in rng.uniform(0, 1, n):
                    x, y, q, v = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, rng.uniform(1, 2.4), ln * rng.uniform(.35, 1); s.fill((116, 82, 56), [x - q, y, x + q, y, x + q * .5, y + v, x - q * .3, y + v * .9])
            elif k == 'b': s.fill(s.tone(it[1], it[2]), soft(np.array(it[2], float).reshape(-1, 2), 1))
            elif k == 'l': s.line(it[1], it[2], it[3])
            elif k == 'e':
                t = np.linspace(0, 2 * np.pi, 48); q = np.c_[it[2] + it[4] * np.cos(t), it[3] + it[5] * np.sin(t)]; s.fill(s.tone(it[1], q), q)
            elif k == 'c':
                _, t, x0, x1, y0, y1, ry, n = it; cx, r = (x0 + x1) / 2, (x1 - x0) / 2
                c = s.tone(t, [x0, y0, x1, y0, x1, y1, x0, y1]); e = np.linspace(np.pi, 0, 61)
                for i in range(20):
                    f = np.interp(i / 19, (0, .22, .45, .57, .67, .78, 1), (1.02, 1.18, 1.05, .80, .46, .22, .12)); g = e[i * 3:i * 3 + 4]; xs = cx + r * np.cos(g); ys = ry * np.sin(g)
                    s.fill(c * f, np.r_[np.c_[xs, y0 + ys], np.c_[xs, y1 + ys][::-1]])
                for j in range(1, n): s.line(c * .6, 1.6, np.c_[cx + r * np.cos(e), y0 + (y1 - y0) * j / n + ry * np.sin(e)])
            elif k == 'd':
                _, cx, cy, rx, ry, h, nm, nr = it; L = np.array([-.24, .87, .43]); L /= np.linalg.norm(L)
                lat = np.linspace(0, np.pi / 2, nr + 1); lon = np.linspace(0, 2 * np.pi, nm + 1)
                pt = lambda a, b: (cx + rx * np.cos(a) * np.cos(b), cy + ry * np.cos(a) * np.sin(b) - h * np.sin(a))
                vx = max(((np.array([np.cos(a) * np.cos(b), np.cos(a) * np.sin(b), np.sin(a)]) @ L, a, b) for a in lat[1:-1] for b in lon[:-1]))      # the four panels round this corner shine
                for b0, b1 in zip(lon[:-1], lon[1:]):
                    for a0, a1 in zip(lat[:-1], lat[1:]):
                        a, b = (a0 + a1) / 2, (b0 + b1) / 2; N = np.array([np.cos(a) * np.cos(b), np.cos(a) * np.sin(b), np.sin(a)])
                        if N[1] * .87 + N[2] * .5 < -.05: continue
                        v = max(0, N @ L); q = [pt(a0, b0), pt(a0, b1), pt(a1, b1), pt(a1, b0)]; g = 30 + 108 * v ** 1.3 + 28 * v ** 10 + 95 * (min(abs(a0 - vx[1]), abs(a1 - vx[1])) < 1e-6 and min(abs(b0 - vx[2]), abs(b1 - vx[2])) < 1e-6)
                        s.fill((g, g, g), q); s.line((g * .6,) * 3, 1.4, q + q[:1])
            elif k == 's':
                _, p, wd, ic = it; p = np.array(p, float).reshape(-1, 2); rng = np.random.default_rng(int(p.sum()))
                d = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; u = np.arange(0, d[-1], 6.); u = np.r_[u, d[-1]]; q = np.c_[np.interp(u, d, p[:, 0]), np.interp(u, d, p[:, 1])]
                tg = np.gradient(q, axis=0); nm = np.c_[tg[:, 1], -tg[:, 0]] / np.hypot(*tg.T)[:, None]; nm *= np.where(nm[:, 1:] > 0, -1, 1)      # square to the edge, upwards
                fz = ndi.gaussian_filter(s.fz.astype(np.float32), .5); e = np.zeros(len(q)); ts = np.arange(-9, wd * 1.5, 4.)      # how much frost the sprite has across the edge, here
                for t in ts: r = q + nm * t; e += ndi.map_coordinates(fz, [(r[:, 1] + s.off[1]) / 8 - .5, (r[:, 0] + s.off[0]) / 8 - .5], order=1)
                e = ndi.gaussian_filter1d(e / len(ts), 1.5); n1 = ndi.gaussian_filter1d(rng.standard_normal(len(q)), 2.); n1 /= n1.std() + 1e-6
                e = wd * np.clip((e - .2) * 2.2, 0, .85) * np.clip(1 + .26 * n1 + .07 * rng.standard_normal(len(q)), .4, 1.5); e[e < 2.4] = 0; lo = 2.2 + 2. * np.abs(rng.standard_normal(len(q)))
                on = np.r_[0, (e > 0).astype(int), 0]; st, en = np.nonzero(np.diff(on) == 1)[0], np.nonzero(np.diff(on) == -1)[0]
                for i, j in zip(st, en):
                    if j - i < 3: continue
                    g, h = q[i:j], e[i:j].copy(); h[[0, -1]] *= .2; lw = lo[i:j] * (h > 0); lw[[0, -1]] = 0
                    s.fill(SNOW, np.r_[g + np.c_[0 * h, lw], (g + nm[i:j] * h[:, None])[::-1]])
                    if ic is not None: s.fill(SHADE, np.r_[g + np.c_[0 * h, lw + 1.5], (g + np.c_[0 * h, lw * .3 - .6])[::-1]])
                for x, ln in ic or []:
                    y = np.interp(x, *(p[np.argsort(p[:, 0])].T)); z = rng.uniform(3, 5.4); s.fill(SNOW, [x - z, y, x + z, y, x + .8, y + ln]); s.fill(SHADE, [x + 1, y, x + z, y, x + .8, y + ln])
            elif k == 'f':
                _, t, x0, y0, x1, y1, wd = it; rng = np.random.default_rng(int(x0 * 3 + y0)); v = np.array([x1 - x0, y1 - y0], float); nrm = np.array([-v[1], v[0]]) / np.hypot(*v) * wd / 2; A, B = np.array([x0, y0.__float__()]), np.array([x1, float(y1)])
                c1, c2 = rng.uniform(.04, .16, 2) * rng.choice([-1, 1], 2); q = [A + nrm + v * c1, A - nrm - v * c1, A + v * .5 - nrm * .9, B - nrm - v * c2, B + nrm + v * c2, A + v * .5 + nrm]
                s.fill(np.array(t) * .5, np.array(q) + [0, wd * .28]); s.fill(t, np.array(q))
        im = cv2.resize(s.im * s.a[..., None], (s.w, s.h), interpolation=cv2.INTER_AREA); a = cv2.resize(s.a, (s.w, s.h), interpolation=cv2.INTER_AREA)
        return im, a


def bags(m, where):
    """Inside the named areas only what is sandbag: tan, in one large piece, its dark joints filled. No wire, crates, snow."""
    f = m[..., :3]; al = m[..., 3] > 120
    tan = al & (where == 255) & (f[..., 0] - f[..., 2] > 16) & (f[..., 1] - f[..., 2] > 8) & (f[..., 0] - f[..., 1] < 45)
    dark = al & (f.max(-1) < 95)
    t = ndi.binary_opening(ndi.binary_closing(np.pad(tan, 12), iterations=9)[12:-12, 12:-12] & (tan | dark), iterations=3); t = ndi.binary_dilation(t, iterations=2)
    a, n = ndi.label(t); sz = np.bincount(a.ravel()); sz[0] = 0; t = ndi.binary_fill_holes((sz > 1500)[a]) & al & (where == 255)
    return ndi.gaussian_filter((t | (al & (where == 100))).astype(np.float32), .7)


def main(key):
    n, th, fr, box, o, x0, y0 = sprite(key); bw, bh = box[2] - box[0], box[3] - box[1]
    sc = min(P.GW * .94 / bw, P.GH * .94 / bh); w, h = round(bw * sc), round(bh * sc); ox, oy = (P.GW - w) // 2, (P.GH - h) // 2
    plan = PLANS[key]; im, a = Draw(o, x0, y0, sc, w, h, th == 'A').run(plan['draw']); blue = np.array(P.BLUE, np.float32)
    cell = im + blue * (1 - a[..., None])
    d = os.path.join(P.OUT, plan.get('art', 'fitted/' + key)); m = np.asarray(Image.open(d + '/master4x.png'), np.float32); k = np.asarray(Image.open(d + '/accent4x.png'), np.float32)
    assert json.load(open(d + '/fit.json'))['box'] == list(box)
    pm = np.zeros((P.GH, P.GW), np.uint8)
    for q in plan['props']: cv2.fillPoly(pm, [np.array(q).reshape(-1, 2) * 2], 255)
    for q in plan.get('whole', []): cv2.fillPoly(pm, [np.array(q).reshape(-1, 2) * 2], 100)
    for q in plan.get('cut', []) + plan.get('clip', []): cv2.fillPoly(pm, [np.round((np.array(q, float).reshape(-1, 2) + [x0 * 8, y0 * 8]) * sc / 8 + [ox, oy]).astype(int)], 0)      # scraps of old crates, iron and wire
    pm = pm[oy:oy + h, ox:ox + w]; pm = bags(m, cv2.resize(pm, (m.shape[1], m.shape[0]), interpolation=cv2.INTER_NEAREST)); pm = cv2.resize(pm, (w, h)).clip(0, 1)
    up = lambda v: np.asarray(Image.fromarray(np.clip(v, 0, 255).astype(np.uint8)).resize((w, h), Image.LANCZOS), np.float32)
    kk = k[..., None] / 255; al = m[..., 3:] / 255
    sh = np.full(k.shape + (1,), .5); lb, nl = ndi.label(k > 110)          # a tall piece without a slit is the banner: its folds stay
    for j, b in enumerate(ndi.find_objects(lb), 1):
        c = lb[b] == j
        if PL.banner(c): sh[b][c] = 0
    rgb = m[..., :3] * (1 - kk) + kk * (sh + (1 - sh) * m[..., :3] / 200) * np.array([250, 0, 250.])
    soft_ = sh[..., 0] == 0                                               # the banner; plates are not cut out, they are made new (plates.py)
    strip = np.zeros(k.shape, bool)
    for j, b in enumerate(ndi.find_objects(lb), 1):
        c = lb[b] == j
        if c.sum() > 250 and c.sum() / c.size < .4: strip[b] |= c         # a thin house-colour strip along an eave
    mk = lambda z: up(ndi.gaussian_filter((ndi.binary_fill_holes(z) & (m[..., 3] > 90)).astype(np.float32), .8) * 255) / 255
    paint = np.maximum(mk(soft_), mk(strip))
    pn, pa, pd = PL.render(h, w, PL.detect(d) + plan.get('plates', []), sc / 4)
    pl = (.55 + .45 * pn / 168) * np.array([232, 0, 232.]) * (1 - pd[..., None]) + pn * pd[..., None]
    cell = cell * (1 - pa[..., None]) + pl * pa[..., None]
    q = np.maximum(pm * up(m[..., 3]) / 255, paint)[..., None]
    cell = cell * (1 - q) + up(rgb * al + blue * (1 - al)) * q
    np.savez_compressed('%s/s_%s_layers.npz' % (INP, key), bags=cv2.resize(pm.astype(np.float32), (m.shape[1], m.shape[0]), interpolation=cv2.INTER_AREA))
    s = np.empty((P.GH, P.GW, 3), np.float32); s[:] = blue; s[oy:oy + h, ox:ox + w] = cell
    out = Image.fromarray(np.clip(s, 0, 255).astype(np.uint8)); out.save('%s/s_%s_1_art.png' % (INP, key))
    out.resize((1168, 876), Image.LANCZOS).save('%s/s_%s_small.png' % (INP, key))
    json.dump(dict(size=[P.GW, P.GH], cells=[dict(name=n, th=th, frame=fr, box=box, cell=[0, 0, P.GW, P.GH], at=[ox, oy, w, h], scale=sc)]),
              open('%s/s_%s.json' % (INP, key), 'w'), indent=1); print(key, 'ok')


if __name__ == '__main__':
    if sys.argv[1] == '--sprite':
        for k in sys.argv[3:]:
            *_, o, x0, y0 = sprite(k); ys, xs = np.nonzero(o[..., 3]); c = np.where(o[..., 3:] > 0, o[..., :3], np.array(P.BLUE, np.uint8))[y0:ys.max() + 3, x0:xs.max() + 3]
            Image.fromarray(c.astype(np.uint8)).resize((c.shape[1] * 8, c.shape[0] * 8), 0).save('%s/spr_%s.png' % (sys.argv[2], k))
    else: [main(k) for k in sys.argv[1:]]
