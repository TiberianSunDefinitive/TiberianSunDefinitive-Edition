"""wear.py KEY DIR: the wear of the 1999 sprite back onto a clean drawing, the way a 3D artist adds it: masks, not paint.

The block plan gives clean, new looking surfaces. Told about wear the model leaves it out or paints it. So it is added here, from
the sprite's own pixels, plane by plane (plan_guide.py knows which texel lies on which plane):
  rust, cool, grime  = pixels of the plane much browner / bluer / darker than the plane itself (on a cylinder: than their column)
  frost        = blue-white pixels (A theatre)
The share of such pixels around a point is only the DENSITY. Where the wear sits is decided by a fine, hard threshold against grain
(streaked downwards on walls for rust) and by the drawn relief: frost lies on raised faces, rust and grime sit in joints.
So there is no soft edge and no cloud, nothing crosses an edge of a plane, and the amount and place are the sprite's.
Colour = the drawn texel times (wear colour / plane colour), both from the sprite: boards and joints stay visible under it.
Options in plans.py, `wear`: dict(rust=, cool=, grime=, frost= strength 0..1, skip=[polygons in plan coordinates]).
Reads master4x_clean.png (kept on the first run), writes master4x.png.
"""
import os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plan_guide as G
from flat_guide import frost
from plans import PLANS


def rank(x):
    """Any field to an even spread 0..1, so that a density d covers the share d of the surface."""
    r = np.empty(x.size, np.float32); r[np.argsort(x.ravel(), kind='stable')] = np.linspace(0, 1, x.size); return r.reshape(x.shape)


def grain(h, w, seed, sig, w8):
    rng = np.random.default_rng(seed); t = 0
    for s, k in zip(sig, w8):
        n = ndi.gaussian_filter(rng.standard_normal((h, w)).astype(np.float32), s); t = t + k * n / n.std()
    return t


def main(key, d):
    n, th, fr, box, o, x0, y0 = G.sprite(key); h, w = o.shape[0] * 4, o.shape[1] * 4; opt = dict(rust=.85, cool=.7, grime=.5, frost=.9, skip=[]); opt.update(PLANS[key].get('wear', {}))
    dr = G.Draw(o, x0, y0, 4, w, h, th == 'A'); dr.run(PLANS[key]['draw']); ids = dr.id[1::3, 1::3].copy()
    src = d + '/master4x_clean.png'
    if not os.path.exists(src): Image.open(d + '/master4x.png').save(src)
    m = np.asarray(Image.open(src)).copy(); f = m[..., :3].astype(np.float32); acc = np.asarray(Image.open(d + '/accent4x.png'))
    free = (m[..., 3] > 200) & (ndi.maximum_filter(acc, 5) < 20)
    free &= np.load('%s/s_%s_layers.npz' % (G.INP, key))['bags'] < .15
    sk = np.zeros((h, w), np.uint8)
    for q in opt['skip']: cv2.fillPoly(sk, [np.round((np.array(q, float).reshape(-1, 2) + [x0 * 8, y0 * 8]) / 2).astype(int)], 1)
    free &= sk == 0
    sp = o[..., :3].astype(np.float32); on = o[..., 3] > 0; fz = frost(sp, on) if th == 'A' else np.zeros(on.shape, bool)
    id1 = ids[2::4, 2::4]; lum = f.mean(-1); rel = (ndi.gaussian_filter(lum, .6) - ndi.gaussian_filter(lum, 3)); rel = np.clip(rel / (ndi.gaussian_filter(lum, 3) + 12), -.6, .6)
    fine = grain(h, w, 5, (.5, 1.1, 2.6), (.75, .7, .4)); rng = np.random.default_rng(7)
    streak = ndi.gaussian_filter(rng.standard_normal((h, w)).astype(np.float32), (5, .9)); streak = streak / streak.std() * .55 + grain(h, w, 9, (.6, 1.5), (.6, .5))
    rime = grain(h, w, 23, (.45, .9, 2.2), (1., .7, .45))                # frost and snow: finer and softer than stains, or it looks like camouflage paint
    out = f.copy(); up = lambda v: cv2.resize(v.astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC); log = [0, 0, 0, 0]
    for i in np.unique(ids[ids > 0]):
        me1 = (id1 == i) & on; me = (ids == i) & free; kd = dr.kind[i]
        if me1.sum() < 40 or me.sum() < 300 or kd == 'b': continue
        good = me1 & ~fz; base = np.median(sp[good], 0) if good.sum() > 12 else sp[me1].mean(0)
        if base.mean() < 5: continue
        br = sp[..., 0] - sp[..., 2]; l = sp.mean(-1); b0, l0 = base[0] - base[2], base.mean(); ref = base[None, None]
        if kd == 'c':                                            # a cylinder is darker to the right by its shape: each column is its own plane
            g = good.astype(np.float32); n0 = ndi.uniform_filter1d(g.sum(0), 5); ref = np.stack([ndi.uniform_filter1d((sp[..., q] * g).sum(0), 5) / np.maximum(n0, .2) for q in range(3)], -1)[None]; b0, l0 = ref[..., 0] - ref[..., 2], ref.mean(-1)
        if kd in 'de': good = good & False                       # bare metal domes: frost only
        kinds = [(good & (br - b0 > 11) & (br > 12), opt['rust'], streak - 1.1 * rel, 0), (good & (br - b0 < -14) & (br < -14) & (th != 'A'), opt['cool'], fine, 3), (good & (l < l0 * .72) & (l0 - l > 9) & (br - b0 <= 11), opt['grime'], fine - 1.4 * rel, 1)]
        if th == 'A': kinds.append((me1 & fz, opt['frost'], rime + 1.6 * rel, 2))
        for hit, k, field, j in kinds:
            if k <= 0 or hit.sum() < 4: continue
            s1 = 1.1 if j != 2 else .7; W = ndi.gaussian_filter(me1.astype(np.float32), s1); den = up(ndi.gaussian_filter(hit.astype(np.float32), s1) / np.maximum(W, .12))
            den = np.clip((den - .12) * 1.15, 0, 1) if j != 2 else np.clip(den * 1.02 - .06, 0, 1)
            t = np.zeros((h, w), np.float32); t[me] = rank(field[me]); a = np.clip((den - (1 - t)) / (.10 if j != 2 else .55) + .5, 0, 1) * (den > .01) * me; a = ndi.gaussian_filter(a, .45) * me
            col = np.median(sp[hit], 0); log[j] += int((a > .5).sum())
            if j != 2:
                bs = base if kd != 'c' else np.median(np.broadcast_to(ref, sp.shape)[hit], 0); new = out * np.clip((col + 4) / (bs + 4), .4, 1.5)
            else:
                # frost: its own light colour, darker where the density is thin (a film), the relief still shows
                hi = np.percentile(sp[hit], 80, 0); lo = np.median(sp[hit], 0); q = np.clip(den * 1.1, 0, 1)[..., None]; new = (lo * (1 - q) + hi * q) * (1 + .55 * rel[..., None] + .05 * fine[..., None])
            a = (a * k)[..., None]; out = out * (1 - a) + new * a
    if th == 'A':                                                # the snow crust itself: grainy, light and blue pixels mixed as in the sprite, not one white moulding
        yard = np.isin(ids, [i for i, k in dr.kind.items() if k == 'b']); crust = (out[..., 2] > 130) & (out[..., 2] > out[..., 0] + 8) & free & ~yard
        sl = sp.mean(-1); blue = ndi.gaussian_filter((fz & (sl < 178)).astype(np.float32), .8) / np.maximum(ndi.gaussian_filter(fz.astype(np.float32), .8), .15); t = np.zeros((h, w), np.float32)
        if crust.sum() > 300:
            t[crust] = rank(rime[crust]); a = ndi.gaussian_filter(np.clip((np.clip(up(blue) * .75, .1, .7) - (1 - t)) / .7 + .5, 0, 1) * crust, .45)[..., None] * crust[..., None]; out = out * (1 - a) + out * np.array([.70, .79, .95], np.float32) * a
    m[..., :3] = np.clip(out, 0, 255); Image.fromarray(m).save(d + '/master4x.png'); print(key, 'wear texels: rust %d grime %d frost %d cool %d' % tuple(log))


if __name__ == '__main__': main(*sys.argv[1:3])
