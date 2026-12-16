"""match_tone.py KEY DIR: gives every plane of a finished drawing the tone of the 1999 sprite back (the model tends to brighten).

One gain per plane of the block plan (plan_guide.py): hard at the plane's edge, the same over the whole plane, so nothing soft
is added. Works on DIR/master4x.png (kept as master4x_drawn.png); house colour, snow, props and small pieces are left alone.
"""
import json, os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plan_guide as G
from plans import PLANS


def main(key, d, lo=.6, hi=1.2):
    n, th, fr, box, o, x0, y0 = G.sprite(key); h, w = o.shape[0] * 4, o.shape[1] * 4
    dr = G.Draw(o, x0, y0, 4, w, h, th == 'A'); im, a = dr.run(PLANS[key]['draw']); ids = dr.id[1::3, 1::3]
    src = d + '/master4x_drawn.png'; src = src if os.path.exists(src) else d + '/master4x.png'
    m = np.asarray(Image.open(src)).copy(); Image.fromarray(m).save(d + '/master4x_drawn.png'); f = m[..., :3].astype(np.float32)
    acc = np.asarray(Image.open(d + '/accent4x.png')); gain, lift = np.ones((h, w, 3), np.float32), np.zeros((h, w, 3), np.float32); log = []
    free = (m[..., 3] > 250) & (ndi.maximum_filter(acc, 7) < 20)
    for i in np.unique(ids[ids > 0]):
        me = ids == i; small = me.sum() < 2600; q = ndi.binary_erosion(me, iterations=1 if small else 3) & free
        if q.sum() < (40 if small else 150): continue
        if im[q].mean(0)[2] > 150 and im[q].mean(0)[0] < 40: continue                            # the key colour of holes
        want = im[q].mean(0) * (1.06 if (dr.piece[1::3, 1::3][q] > 0).mean() > .3 else .97); med = np.median(f[q], 0); near = np.abs(f[q] - med).sum(-1) < 110; has = f[q][near].mean(0)      # snow and bags on it do not vote
        gl = np.clip(want.mean() / max(has.mean(), 4), lo, hi); cr = want / np.maximum(has, 4); cr = np.clip(cr / cr.mean(), *((.6, 1.5) if small else (.85, 1.18))) ** .85; g = gl * cr; gain[me] = 1 + .85 * (g - 1)
        if has.mean() < want.mean() * .45: lift[me] = (want - has) * .85; gain[me] = 1          # drawn pitch black: light is added, there is nothing to multiply
        log.append('%d:%.2f' % (i, g.mean()))
    for i in [k for k, v in dr.kind.items() if v == 'c']:                                              # round walls: the fall of light over the width, from the plan
        q = (ids == i) & free; n0 = q.sum(0); ok = n0 > 12; x = np.arange(w); pf = lambda v: np.interp(x, x[ok], ndi.gaussian_filter1d((v.mean(-1) * q).sum(0)[ok] / n0[ok], 3))
        if ok.sum() > 20: gain = np.where((ids == i)[..., None], gain * np.clip((pf(im) + 2) / (pf(f * gain) + 2), .35, 1.3)[None, :, None] ** .9, gain).astype(np.float32)
    # piece by piece: the colour of each stone and slate the way to the plan's (hard at the joints); one the model made shine comes all the way
    share = PLANS[key].get('piece', .5); pc = cv2.resize(dr.piece.astype(np.float32), (w, h), interpolation=cv2.INTER_NEAREST).astype(np.int32); top = pc.max()
    if top and share:
        cnt = np.bincount(pc[free], minlength=top + 1).astype(np.float32); av = lambda v: np.stack([np.bincount(pc[free], weights=v[..., i][free], minlength=top + 1) for i in range(3)], 1) / np.maximum(cnt, 1)[:, None]
        g1 = (av(im) + 3) / (av(f * gain) + 3); k1 = np.where((g1.mean(1) < .75) | (g1.mean(1) > 1.4), .9, share)[:, None]; g1 = np.clip(g1, .5, 1.7) ** k1; g1[cnt < 8] = 1; g1[0] = 1; gain = gain * g1[pc].astype(np.float32)
    keep = cv2.GaussianBlur((cv2.GaussianBlur((f.max(-1) > 150).astype(np.float32), (0, 0), 1.2) * (f[..., 2] > f[..., 0] + 6)), (0, 0), .8).clip(0, 1) if th == 'A' else np.zeros((h, w), np.float32)
    gain = cv2.GaussianBlur(gain, (0, 0), .7); gain = 1 + (gain - 1) * (1 - keep)[..., None] * (acc < 20)[..., None]; cold = keep > .6
    if cold.sum() > 200:                                                    # snow: blue-white as in the sprite, whatever the drawing made of it
        c0 = np.median((f * gain)[cold], 0); c1 = np.array([.84, .925, 1.]) * max(c0.max(), 205); gain *= 1 + keep[..., None] * (np.clip(c1 / c0, .85, 1.18) - 1).astype(np.float32)
    bag = (f[..., 0] - f[..., 2] > 22) & (f[..., 1] - f[..., 2] > 12)
    prop = np.zeros((G.P.GH, G.P.GW), np.uint8); [cv2.fillPoly(prop, [np.array(q).reshape(-1, 2) * 2], 255) for q in PLANS[key]['props']]
    c = json.load(open(d + '/fit.json')); ox, oy, sw, sh = c['at']; prop = cv2.resize(prop[oy:oy + sh, ox:ox + sw], (w, h), interpolation=cv2.INTER_NEAREST) > 0
    bag = ndi.binary_closing(bag & prop, iterations=4)
    gain[bag] = 1
    hole = ndi.binary_dilation((im[..., 2] > 150) & (im[..., 0] < 40) & (im[..., 1] < 40), iterations=5) & (f[..., 2] > f[..., :2].max(-1) * 1.5) & (f[..., 2] > 45)      # rests of the key colour round a hole
    m[..., 3][hole] = 0
    for q in PLANS[key].get('clip', []):                                 # what the model put where the sprite has nothing
        z = np.zeros((h, w), np.uint8); cv2.fillPoly(z, [np.round((np.array(q, float).reshape(-1, 2) + [x0 * 8, y0 * 8]) * 8).astype(int)], 255, cv2.LINE_AA, 4); m[..., 3] = (m[..., 3] * (1 - z / 255.)).astype(np.uint8)
    m[..., :3] = np.clip(f * gain + cv2.GaussianBlur(lift, (0, 0), .7) * ~bag[..., None] * (acc < 20)[..., None], 0, 255)
    if th != 'A':                                                           # a blue cast on stone and slate the sprite does not have
        g = m[..., :3].astype(np.float32); cold = np.clip(g[..., 2] - g[..., :2].max(-1) - 2, 0, None) * ((pc > 0) & (im[..., 2] <= im[..., 0] + 4)); g[..., 2] -= cold * .9; m[..., :3] = g.clip(0, 255)
    Image.fromarray(m).save(d + '/master4x.png'); print(key, 'gain per plane', *log)


if __name__ == '__main__':
    main(*sys.argv[1:3])
