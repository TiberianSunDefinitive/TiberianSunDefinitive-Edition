"""snow_layer.py KEY ... : settled snow, computed, on a clean roof (wave 3800, owner-7). Writes G/trial/<KEY>_sn. No drawing, no browser.

Level of looks: trial/ABAN15_A0_hs. The snow is a height field over the roof plane, seen from the game's camera: every point of it is lifted by its
height, so it hides the roofing behind its upper edge and shows its side along the lower one. Light from the upper left.
Table snow_layer_keys.py, LAYER[KEY], master4x pixels, applied in this order:
  base     folder (default G/trial/<KEY>_hs); ice = the older drawing for restore (default G/trial/<KEY>_ice)
  restore  polygons taken back from `ice` (props that a removal area had cut)
  cut      polygons made transparent; cutsnow: only the cold (snow) pixels in them
  grow     (polygon, source polygon): transparent or pale-rimmed places in the polygon get the material of the source (a roof running behind a chimney)
  roofs    dict(poly, src): everything in `poly` that is old snow (or listed in `refill`) is filled with pieces of the same roofing that fit their surroundings
  refill   polygons on a roof that are filled like old snow (flat black shapes)
  keep     polygons on a roof that stay on top of the snow (boxes, timber, stones); inside them bright snow pixels stay as drawn
  frost    strength of the cool tint on the roofing (0 = none); it follows the drawn shingles and the sprite's blue
  snow     list of dict: thr = limit on the sprite's smoothed blue (None: only hand shapes), poly = where, add / sub = hand shapes (smooth curve through the points),
           clip = where it may be seen (far edges a little outside the roof, near edges exactly at the parapet; leave out at eaves: there it hangs over),
           smooth = calm of the outline in pixels, min = smallest patch (sprite pixels), H = thickness, eave = (x0,y0,x1,y1,...) line where it is
           thicker (by the share `boost`), over = may cover the keep areas
  ground   dict(poly, H, own, calm, force): painted snow in the polygon (bright or cold pixels) becomes the same matt snow; props in it stay;
           calm = smoothing of the outline against the ground, force = polygons that are snow whatever they show;
           own = True: every piece is its own small body (sills, boards, wall foot)
  calm     polygons: blue glaze left over in broken woodwork becomes dark grey; rows = True: frost follows drawn shingle rows
  despill  polygons: dark blue rest of the colour key becomes neutral
  line     (colour, (x0,y0,x1,y1), width): the dark joint at a parapet drawn anew
  hole     dict(poly, beams=[(x0,y0,x1,y1,width)]): a hole in the roof with a broken edge and depth, instead of a flat black polygon
  mend     polygons: small spots filled from around; drop: polygons, loose crumbs made transparent
"""
import json, os, sys
import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
from scipy.interpolate import splprep, splev
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import prep as P
G = P.OUT + '/'; S = 4
#        height side ->            shade, half, flat top, facing the light
RAMP_X = np.array([-.75, -.42, -.16, 0, .13, .5]); RAMP_C = np.array([(92, 103, 122), (134, 148, 172), (186, 200, 221), (212, 224, 240), (221, 232, 246), (233, 241, 250)], np.float32)
LAYER = {}
exec(open(os.path.join(HERE, 'snow_layer_keys.py'), encoding='utf8').read())


def poly(p, w, h, s=1):
    if len(p) == 4: p = (p[0], p[1], p[2], p[1], p[2], p[3], p[0], p[3])
    im = Image.new('L', (w * s, h * s), 0); ImageDraw.Draw(im).polygon([(p[i] * s, p[i + 1] * s) for i in range(0, len(p), 2)], fill=255)
    return np.asarray(im) > 0


def curve(p, w, h, s):
    """Closed smooth curve through hand-set points."""
    q = np.array(p, float).reshape(-1, 2); q = np.vstack([q, q[:1]]); t, _ = splprep(q.T, s=0, per=1, k=3); x, y = splev(np.linspace(0, 1, 400), t)
    return poly(np.stack([x, y], 1).ravel().tolist(), w, h, s)


def noise(rng, shape, sg):
    k = max(1, int(sg / 2)); n = ndi.gaussian_filter(rng.normal(size=(shape[0] // k + 2, shape[1] // k + 2)), sg / k); n /= n.std()
    return cv2.resize(n.astype(np.float32), None, fx=k, fy=k, interpolation=cv2.INTER_CUBIC)[:shape[0], :shape[1]]


def sprite(f):
    b, _ = P.body(f['name'], f['th'], f['frame']); return P.crop(b, (b.shape[1] // 2, b.shape[0] // 2), f['box'], 0)


def field(sp, w, h, sg=.75):
    b = sp[..., 2].astype(np.float32); on = sp[..., 3] > 0; i = ndi.distance_transform_edt(~on, return_indices=True)[1]
    return ndi.gaussian_filter(b[i[0], i[1]], sg)


def refill(C, hole, good, rng, tile=(34, 26), pad=9, reach=150):
    """Fill `hole` tile by tile with pieces of the same roofing whose surroundings fit (keeps shingle rows running)."""
    C = C.copy(); hole = hole.copy(); known = good & ~hole; src = known.copy(); H, W = hole.shape
    bad = (~src).astype(np.float32)
    while hole.any():
        near = ndi.uniform_filter(known.astype(np.float32), (2 * pad + 5, 2 * pad + 5)) * hole; y, x = np.unravel_index(np.argmax(near), near.shape)
        if near[y, x] == 0: break
        y0, x0 = max(pad, min(H - pad - tile[1], y - tile[1] // 2)), max(pad, min(W - pad - tile[0], x - tile[0] // 2)); y0, x0 = int(y0), int(x0)
        t = np.s_[y0 - pad:y0 + tile[1] + pad, x0 - pad:x0 + tile[0] + pad]; T = C[t].astype(np.float32); kn = known[t].astype(np.float32); need = hole[t].astype(np.float32)
        ya, yb, xa, xb = max(0, t[0].start - reach), min(H, t[0].stop + reach), max(0, t[1].start - reach), min(W, t[1].stop + reach); R = C[ya:yb, xa:xb].astype(np.float32); B = bad[ya:yb, xa:xb]
        sc = sum(cv2.matchTemplate(R[..., c], T[..., c], cv2.TM_SQDIFF, mask=kn) for c in range(3)) / (kn.sum() * 3 + 1)
        miss = cv2.matchTemplate(B, need, cv2.TM_CCORR); sc = sc + miss / need.sum() * 4000 + (miss > .5) * 60
        c = np.argsort(sc.ravel())[:5]; c = c[rng.integers(0, 1 + (sc.ravel()[c] < sc.ravel()[c[0]] * 1.12 + 1).sum() - 1 or 1)]; sy, sx = np.unravel_index(c, sc.shape)
        pc = R[sy:sy + T.shape[0], sx:sx + T.shape[1]]; ok = (B[sy:sy + T.shape[0], sx:sx + T.shape[1]] < .5) & (need > 0)
        if not ok.any(): ok = need > 0
        e = ndi.gaussian_filter(ok.astype(np.float32), 1.0)[..., None]; e = np.where(ok[..., None], np.maximum(e, .5), np.where(kn[..., None] > 0, e * .8, 0))
        off = (np.median(T[kn > 0], 0) - np.median(pc[kn > 0], 0)) * .5 if kn.sum() > 40 else 0
        m = np.where(ok[..., None], pc + off, T * (1 - e) + (pc + off) * e); C[t] = m; known[t] |= ok; hole[t] &= ~ok
    return C


def solid(mask, H, rng, eave=None, rim=4.5, bump=.5, boost=.45):
    """Height (pixels of the 4x picture, on the S grid) of a settled layer over `mask`."""
    if eave is not None:
        ln = Image.new('L', mask.shape[::-1], 0); q = [(eave[i] * S, eave[i + 1] * S) for i in range(0, len(eave), 2)]; ImageDraw.Draw(ln).line(q, fill=255, width=1); de = ndi.distance_transform_edt(np.asarray(ln) == 0) / S
    d = ndi.distance_transform_edt(mask) / S; r = lambda v: np.sqrt(1 - (1 - np.clip(v, 0, 1)) ** 2)
    z = H * (.72 * r(d / rim) + .28 * r(d / (rim * 3.2)))
    if eave is not None: z = z * (1 + boost * np.exp(-(de / 7) ** 2))
    z = z + bump * noise(rng, mask.shape, 9 * S) * np.clip(d / 8, 0, 1) + .1 * bump * noise(rng, mask.shape, 3.2 * S) * np.clip(d / 6, 0, 1)
    return np.where(mask, np.maximum(ndi.gaussian_filter(z, .8 * S), 0), 0)


def render(mask, z, rng, light=(-.62, -.5), gain=1.0):
    """-> colour, cover, contact shadow; all on the S grid."""
    gx, gy = ndi.gaussian_filter(z, .6 * S, order=(0, 1)) * S, ndi.gaussian_filter(z, .6 * S, order=(1, 0)) * S      # slope in pixels per pixel
    lit = (gx * -light[0] + gy * -light[1]) / np.sqrt(1 + .6 * (gx ** 2 + gy ** 2)) * .78 * gain
    hh, ww = mask.shape; top = int(np.ceil(z.max() * S)) + 1; val = np.full(mask.shape, np.nan, np.float32); cov = np.zeros(mask.shape, bool)
    for o in range(top, -1, -1):                            # the point nearest to the camera wins
        zz = np.zeros_like(z); ll = np.zeros_like(z); mm = np.zeros_like(mask); n = hh - o; zz[:n] = z[o:]; ll[:n] = lit[o:]; mm[:n] = mask[o:]
        hit = mm & (zz * S >= o) & ~cov; val[hit] = ll[hit]; cov |= hit
    v = np.where(cov, val, 0); v = ndi.gaussian_filter(v, .3 * S) / np.maximum(ndi.gaussian_filter(cov.astype(np.float32), .3 * S), 1e-3)
    c = np.stack([np.interp(v, RAMP_X, RAMP_C[:, i]) for i in range(3)], -1).astype(np.float32)
    g = noise(rng, mask.shape, .55 * S) * 1.3 + noise(rng, mask.shape, 1.6 * S) * 1.0; c += g[..., None]
    up = np.roll(cov, (round(1.1 * S), round(.8 * S)), (0, 1)); sh = np.maximum(ndi.gaussian_filter(up.astype(np.float32), .7 * S) * .62, ndi.gaussian_filter(np.roll(cov, (round(2.4 * S), round(1.6 * S)), (0, 1)).astype(np.float32), 1.8 * S) * .34)
    return c, cov.astype(np.float32), sh


def down(a): return cv2.resize(a.astype(np.float32), (a.shape[1] // S, a.shape[0] // S), interpolation=cv2.INTER_AREA)


def shape(o, sp, w, h, rng):
    m = np.zeros((h * S, w * S), np.float32)
    if o.get('thr') is not None:
        b = field(sp, w, h)
        if 'poly' in o:                                     # the snow runs on over the edge of the roof; `clip` ends it there
            q = cv2.resize(poly(o['poly'], w, h).astype(np.float32), (w // 4, h // 4), interpolation=cv2.INTER_AREA) > .9; i = ndi.distance_transform_edt(~q, return_indices=True)[1]; b = b[i[0], i[1]]
        u = cv2.resize(b, (w * S, h * S), interpolation=cv2.INTER_CUBIC); u = cv2.GaussianBlur(u, (0, 0), 2.6 * S)
        m = (u + 5 * noise(rng, m.shape, 7 * S) + 2.5 * noise(rng, m.shape, 3 * S) > o['thr']).astype(np.float32)
    for p in o.get('add', []): m = np.maximum(m, curve(p, w, h, S))
    for p in o.get('sub', []): m *= ~curve(p, w, h, S)
    sg = o.get('smooth', 3.2); b = m > .5
    if sg:                                                  # calm the outline: smooth the distance, not the mask, so thin runs survive
        d = (ndi.distance_transform_edt(b) - ndi.distance_transform_edt(~b)) / S; d = ndi.gaussian_filter(np.clip(d, -9, 9), sg * S) + o.get('torn', 1) * (.75 * noise(rng, m.shape, 9 * S) + .5 * noise(rng, m.shape, 4 * S) + .14 * noise(rng, m.shape, 1.6 * S)); b = d > .0
    lab, n = ndi.label(b); sz = np.bincount(lab.ravel()); sz[0] = 0; b = np.isin(lab, np.nonzero(sz >= o.get('min', 5) * (4 * S) ** 2)[0])
    lab, n = ndi.label(~b); sz = np.bincount(lab.ravel()); b |= np.isin(lab, np.nonzero(sz < 8 * (4 * S) ** 2)[0]) & ~b
    return b


def build(k):
    o = LAYER[k]; R = lambda d, n: np.asarray(Image.open(d + '/' + n).convert('RGBA' if n[0] == 'm' else 'L'), np.float32).copy()
    base, ice = o.get('base', G + 'trial/%s_hs' % k), o.get('ice', G + 'trial/%s_ice' % k); M, A = R(base, 'master4x.png'), R(base, 'accent4x.png'); f = json.load(open(base + '/fit.json'))
    h, w = A.shape; rng = np.random.default_rng(o.get('seed', 5)); sp = sprite(f); Pm = lambda L_: np.any([poly(p, w, h) for p in L_], 0) if L_ else np.zeros((h, w), bool)
    if o.get('restore'):
        I, IA = R(ice, 'master4x.png'), R(ice, 'accent4x.png'); q = Pm(o['restore']); M[q] = I[q]; A[q] = IA[q]
    C, al = M[..., :3], M[..., 3]
    for p in o.get('cutsnow', []): q = poly(p, w, h) & ((C[..., 2] - C[..., 0] > 2) | (al < 250)); al[q] = 0
    lum = lambda: C @ np.array([.3, .59, .11], np.float32)
    for p in o.get('cut', []): al[poly(p, w, h)] = 0
    for p in o.get('mend', []):
        i = ndi.distance_transform_edt(al < 200, return_indices=True)[1]; q = poly(p, w, h); C[q] = cv2.inpaint(C[i[0], i[1]].clip(0, 255).astype(np.uint8), q.astype(np.uint8), 3, cv2.INPAINT_TELEA)[q]
    keep = Pm(o.get('keep', []))
    for p, s_ in o.get('grow', []):
        q = poly(p, w, h) & ~ndi.binary_dilation(A > 12, iterations=1); src = poly(s_, w, h) & ~q & (A < 12); full = refill(C, q, src, rng); C[q] = full[q]; al[q] = 255
    roof = np.zeros((h, w), bool); extra = Pm(o.get('refill', []))
    for r in o.get('roofs', []):
        q = poly(r['poly'], w, h); L = lum(); warm = (C[..., 2] - C[..., 0] < -5) & (L > 95); body = al > 250       # warm = stone parapet, never snow
        old = q & ~keep & ndi.binary_dilation((L > r.get('old', 112)) & ~keep & ~warm & q, iterations=3) & ~warm | extra & q; old &= body
        C[...] = refill(C, old, q & ~keep & ~old & ndi.binary_erosion(q & body, iterations=3), rng); roof |= q & ~keep & body & ~warm
        e = (ndi.binary_dilation(old, iterations=2) & ndi.binary_dilation(keep, iterations=1) & (al > 250)); e[:] = e & ~ndi.binary_erosion(keep, iterations=1); C[e] = np.dstack([ndi.gaussian_filter(C[..., i], .8) for i in range(3)])[e]      # no stair-steps where a stone met the old snow
    for p in o.get('calm', []):
        q = poly(p, w, h); L = lum(); z = ndi.gaussian_filter((q & (C[..., 2] - C[..., 0] > 8) & (L < 185) & (A < 40)).astype(np.float32), .7)[..., None]; C[...] = C * (1 - z) + z * np.clip(L * .55, 0, 72)[..., None] * np.array([.97, 1, 1.06])
    for col, ln, wd in o.get('line', []):                   # joint between roof and parapet, where the old snow lay on it
        im = Image.new('L', (w * S, h * S), 0); ImageDraw.Draw(im).line([v * S for v in ln], fill=255, width=round(wd * S)); e = down(np.asarray(im) / 255)[..., None] * (A < 12)[..., None]; C[...] = C * (1 - e) + e * np.array(col, np.float32)
    for x in o.get('hole', []): hole(x, C, A, w, h, rng)
    # frost: cool light in the shingles, not over them
    if o.get('frost'):
        b = sp.astype(np.float32); cold = np.clip((b[..., 2] - .5 * b[..., 0] - .5 * b[..., 1] - 6) / 50, 0, 1) * (sp[..., 3] > 0); u = np.clip(cv2.resize(ndi.gaussian_filter(cold, 1.5), (w, h), interpolation=cv2.INTER_CUBIC), 0, 1); u = np.clip(u / max(u[roof].max(), .3), 0, 1)
        L = lum(); loc = ndi.gaussian_filter(L * roof, 5) / np.maximum(ndi.gaussian_filter(roof.astype(np.float32), 5), .05); body = np.clip((L - loc) / 14 + .62, .1, 1.25) if o.get('rows') else np.clip((L - loc) / 40 + .8, .4, 1.2)
        a = (o['frost'] * (.18 + .82 * u) * body * (1 + .05 * noise(rng, L.shape, 1.1)) * roof)[..., None].clip(0, .6); C[...] = C * (1 - a) + a * np.array([148, 166, 200], np.float32)
    for g in o.get('ground', []): ground(g, C, al, A, w, h, rng)
    for p in o.get('despill', []):
        L = lum(); q = poly(p, w, h) & (C[..., 2] - C[..., 0] > 24) & (L < 165) & (A < 40); C[q] = (L[q] * .8)[:, None] * np.array([1.02, 1, .96])
    for s in o.get('snow', []):
        m = shape(s, sp, w, h, rng)
        z = solid(m, s.get('H', 4.6), rng, s.get('eave'), rim=s.get('rim', 4.5), bump=s.get('bump', .5), boost=s.get('boost', .45)); c, cov, sh = render(m, z, rng); cov, sh = down(cov), down(sh); c = down(c)
        veto = np.zeros((h, w), np.float32) if s.get('over') else keep.astype(np.float32)
        if not s.get('over') and keep.any(): veto = np.clip(ndi.gaussian_filter(down(np.any([poly(p, w, h, S) for p in o['keep']], 0)), .3), 0, 1)
        lim = down(poly(s['clip'], w, h, S)) if 'clip' in s else None
        onA = al / 255; e = np.clip(cov * (1 - veto), 0, 1); sh = np.clip(sh * (1 - veto), 0, 1) * (1 - e)
        if lim is not None: e = e * lim; sh = sh * lim
        C[...] = C * (1 - sh[..., None] * np.array([1, .97, .9], np.float32)); na = e + onA * (1 - e); C[...] = (c * e[..., None] + C * (onA * (1 - e))[..., None]) / np.maximum(na, 1e-3)[..., None]; al[...] = na * 255; A *= 1 - e
        if s.get('debug'): print(k, 'snow %.0f px' % cov.sum())
    for p in o.get('drop', []): al[poly(p, w, h)] = 0
    out = G + 'trial/%s_sn' % k; os.makedirs(out, exist_ok=True); C[al < 1] = 0
    Image.fromarray(np.dstack([C, al]).round().clip(0, 255).astype(np.uint8)).save(out + '/master4x.png'); Image.fromarray(A.round().clip(0, 255).astype(np.uint8)).save(out + '/accent4x.png')
    f['snow_layer'] = dict(base=base.replace('\\', '/')); json.dump(f, open(out + '/fit.json', 'w')); print(out)


def hole(x, C, A, w, h, rng):
    """Hole in a roof: broken edge, the roof boards' thickness on its upper side, dim rafters in the dark."""
    m = poly(x['poly'], w, h, S).astype(np.float32); d = (ndi.distance_transform_edt(m) - ndi.distance_transform_edt(m < .5)) / S; m = d + .55 * noise(rng, m.shape, 1.1 * S) > 0
    c = np.empty(m.shape + (3,), np.float32); c[:] = (11, 11, 13); yy = np.mgrid[:m.shape[0], :m.shape[1]][0] / S; ys = np.nonzero(m.any(1))[0] / S; c += (np.clip(1 - (yy - ys[0]) / max(ys[-1] - ys[0], 1), 0, 1) * 7)[..., None]
    for a in x.get('beams', []):
        im = Image.new('L', m.shape[::-1], 0); ImageDraw.Draw(im).line([v * S for v in a[:4]], fill=255, width=round(a[4] * S)); b = np.asarray(im) > 0; t = np.roll(b, round(1.0 * S), 0) & b; c[b] = (62, 49, 34); c[t] = (34, 27, 20)
    lip = m & ~np.roll(np.roll(m, round(2.2 * S), 0), round(.8 * S), 1); c[lip] = (58, 50, 42); e2 = m & ~np.roll(m, round(.8 * S), 0); c[e2] = (84, 78, 72); c += noise(rng, m.shape, .8 * S)[..., None] * 2.2
    e = down(m)[..., None]; C[...] = C * (1 - e) + down(c) * e


def ground(g, C, al, A, w, h, rng):
    """Painted ground snow -> the same matt snow. Props (warm or dark pixels) keep their pixels; their soft rims are re-mixed."""
    q = poly(g['poly'], w, h); L = C @ np.array([.3, .59, .11], np.float32); cold = C[..., 2] - C[..., 0]
    k = np.clip((L - g.get('lo', 105)) / 50, 0, 1) * np.clip((cold - g.get('cold', -4)) / 10, 0, 1) * q * (A < 60)
    k = np.maximum(k, np.clip((cold - 28) / 20, 0, 1) * (L > 60) * q * (A < 60))
    big = ndi.binary_opening(k > .5, iterations=1); k *= ndi.binary_dilation(big, iterations=3)
    for p in g.get('force', []): k[poly(p, w, h)] = 1
    i = ndi.distance_transform_edt(al < 252, return_indices=True)[1]; rim = (al < 252) & q; k[rim] = k[i[0], i[1]][rim]         # half-covered edge pixels belong to what they edge
    if g.get('calm'):                                       # outline against the ground: no scallops, no horns
        prop = (al > 110) & (k < .4); near_ = ndi.binary_dilation((k > .5) & (al > 110), iterations=4) & q & ~prop & (A < 60); b = ndi.gaussian_filter(cv2.resize((al / 255).astype(np.float32), (w * S, h * S), interpolation=cv2.INTER_LINEAR), g['calm'] * S) + .035 * noise(rng, (h * S, w * S), 4 * S) > .5
        b = down(b.astype(np.float32)); k[near_ & (al < 252)] = 1; al[near_] = b[near_] * 255
    open_ = ndi.binary_dilation(al < 100, iterations=1); m = cv2.resize(((al > 110) & q).astype(np.float32), (w * S, h * S), interpolation=cv2.INTER_CUBIC); m = ndi.gaussian_filter(m, .6 * S) > .5
    if g.get('own'): m = ndi.gaussian_filter(cv2.resize(k.astype(np.float32), (w * S, h * S), interpolation=cv2.INTER_CUBIC), .3 * S) > .4        # small pieces on sills and boards: each one its own body
    z = solid(m, g.get('H', 3.4), rng, rim=g.get('rim', 4), bump=g.get('bump', .9)); c, cov, sh = render(m, z, rng); c = down(c)
    # shadow that the props throw on the snow: only the broad darkening of the old picture, never its streaks
    wt = k + 1e-3; br = ndi.gaussian_filter(L * wt, 2.2) / ndi.gaussian_filter(wt, 2.2); f = np.clip(br / g.get('white', 205), .62, 1.0); f = 1 - (1 - f) * g.get('shade', .8)
    near = 1 - .3 * np.clip(ndi.gaussian_filter(((k < .3) & (al > 200)).astype(np.float32), 1.6) * 1.4, 0, 1)
    if g.get('own'): f, near = np.ones_like(f), 1.0; c = np.where(down(cov)[..., None] > .2, c, RAMP_C[2])
    c = c * (np.asarray(f * near))[..., None]; C[...] = C * (1 - k[..., None]) + c * k[..., None]


if __name__ == '__main__':
    [build(k) for k in sys.argv[1:]]
