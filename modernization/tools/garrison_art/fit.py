"""fit.py: a generated garrison sheet back onto the game's own canvases.

    py -I fit.py SHEET RAWFILE [OUTTAG]

For each cell: keys the blue, refines the registration against the original sprite, reduces to a 4x master and
splits the magenta into a house-colour (accent) plane. Writes graphics/garrison_art/fitted/<NAME>_<TH><FRAME>[tag]/
{master4x,accent4x}.png plus fit.json: the canvas box in pixels from the draw point and the registration found.
"""
import json, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
import os as _o
sys.path.insert(0, _o.path.dirname(_o.path.abspath(__file__)))
import prep as P
import dealias as DA
K = 4


def lum(rgb):
    return rgb[..., 0] * .299 + rgb[..., 1] * .587 + rgb[..., 2] * .114


def split_magenta(rgba):
    """Accent 0..255 and the neutral (grey) colour under it."""
    f = rgba[..., :3].astype(np.float32)
    r, g, b = f[..., 0], f[..., 1], f[..., 2]
    m = np.minimum(r, b)
    ex = np.clip(m - g, 0, None)
    pure = ex / np.maximum(m, 1)
    bal = 1 - np.clip((np.abs(r - b) / np.maximum(np.maximum(r, b), 1) - .25) / .25, 0, 1)
    a = np.clip((pure - .30) / .40, 0, 1) * bal * np.clip((ex - 10) / 18, 0, 1)
    grey = np.clip(m * .80 + g * .20, 0, 255)[..., None].repeat(3, -1)
    n = f * (1 - a[..., None]) + grey * a[..., None]
    # what magenta bleed is left on the edges goes to grey
    left = np.clip(np.minimum(n[..., 0], n[..., 2]) - n[..., 1], 0, None) * (ndi.maximum_filter(a, 5) > .2)
    n[..., 0] -= left; n[..., 2] -= left
    return np.round(a * 255).astype(np.uint8), np.dstack([np.clip(n, 0, 255).astype(np.uint8), rgba[..., 3]])


def key_all(rgb):
    """DA.key_blue_clean keeps only pieces near the main body; poles and lamp posts stand apart. Feed it one big piece:
    key as it does, then bring back every other piece of 60+ pixels that is clearly not background."""
    main, _ = DA.key_blue_clean(rgb, 8)
    f = rgb.astype(np.float32)
    ex = f[..., 2] - np.maximum(f[..., 0], f[..., 1])
    al = 1 - np.clip((ex - 15) / 165, 0, 1)
    lab, n = ndi.label(al > .45)
    size = np.bincount(lab.ravel()); size[0] = 0
    lost = np.zeros(n + 1, bool)
    got = ndi.maximum(main[..., 3], lab, np.arange(n + 1))
    lost[1:] = (size[1:] >= 60) & (np.asarray(got)[1:] < 100)
    m = ndi.binary_dilation(lost[lab], iterations=3) & (main[..., 3] == 0)
    if m.any():
        a = np.maximum(al, .1)[..., None]
        fg = np.clip((f - (1 - al[..., None]) * np.array([0, 0, 255.])) / a, 0, 255)
        fg[..., 2] = np.minimum(fg[..., 2], np.maximum(fg[..., 0], fg[..., 1]) + 12)
        main = main.copy()
        main[m, :3] = fg[m]; main[m, 3] = (al * 255)[m]
    # blue enclosed by the building (glass, solar panels) is not background: keep it whole, opaque, in its own colour
    bg = main[..., 3] < 128; bl, nb = ndi.label(bg)
    edge = np.unique(np.concatenate([bl[0], bl[-1], bl[:, 0], bl[:, -1]]))
    enc = bg & ~np.isin(bl, edge) & (np.maximum(f[..., 0], f[..., 1]) > 45)
    enc |= (main[..., 3] < 250) & ndi.binary_erosion(~np.isin(bl, edge) & (ndi.binary_dilation(~bg, iterations=1)), iterations=1) & (ndi.uniform_filter((main[..., 3] > 128).astype(np.float32), 5) > .9) & (np.maximum(f[..., 0], f[..., 1]) > 45)
    if enc.any():
        main = main.copy(); main[enc, :3] = rgb[enc]; main[enc, 3] = 255
    return main


def register(sub, want, at, sc):
    """Small search for scale and offset: the source pixel of the canvas corner. Scored on edges of the original."""
    H, W = want.shape[:2]
    wl = lum(want[..., :3].astype(np.float32)) * (want[..., 3] > 0)
    we = np.hypot(ndi.sobel(wl, 0), ndi.sobel(wl, 1)); we = ndi.gaussian_filter(we, .7)
    top = np.ones((H, W), bool)
    ys = np.nonzero((want[..., 3] > 0).any(1))[0]
    top[int(ys[0] + (ys[-1] - ys[0]) * .72):] = False      # the sandbagged foot does not vote
    w0 = we[top] - we[top].mean()
    L = lum(sub[..., :3].astype(np.float32)) * (sub[..., 3] / 255.)

    def score(s, ox, oy):
        im = Image.fromarray(L.astype(np.float32)).transform((W, H), Image.AFFINE, (s, 0, ox, 0, s, oy), Image.BICUBIC)
        g = np.asarray(im); e = np.hypot(ndi.sobel(g, 0), ndi.sobel(g, 1)); e = ndi.gaussian_filter(e, .7)[top]
        e = e - e.mean()
        return float((e * w0).sum() / (np.sqrt((e * e).sum() * (w0 * w0).sum()) + 1e-6))
    L = ndi.gaussian_filter(L, sc * .35)
    best = (score(sc, *at), sc, at[0], at[1])
    for ds, rng, st in ((.03, 4, 1.0), (.012, 1.5, .5), (.005, .6, .2)):
        c = best
        for s in np.linspace(c[1] * (1 - ds), c[1] * (1 + ds), 5):
            mx, my = c[2] + (c[1] - s) * W / 2, c[3] + (c[1] - s) * H / 2
            for dx in np.arange(-rng, rng + 1e-6, st):
                for dy in np.arange(-rng, rng + 1e-6, st):
                    v = score(s, mx + dx * sc, my + dy * sc)
                    if v > best[0]:
                        best = (v, s, mx + dx * sc, my + dy * sc)
    return best


def fit(sheet, raw, tag=''):
    meta = json.load(open(os.path.join(P.OUT, 'inputs', sheet + '.json')))
    im = np.asarray(Image.open(raw).convert('RGB'))
    fx, fy = im.shape[1] / meta['size'][0], im.shape[0] / meta['size'][1]
    for c in meta['cells']:
        x, y, w, h = c['cell']
        x0, y0, x1, y1 = round(x * fx), round(y * fy), round((x + w) * fx), round((y + h) * fy)
        sub = key_all(im[y0:y1, x0:x1])
        box = c['box']; W, H = box[2] - box[0], box[3] - box[1]
        a, _ = P.body(c['name'], c['th'], c['frame'])
        want = P.crop(a, (a.shape[1] // 2, a.shape[0] // 2), box, 0)
        sc = c['scale'] * (fx + fy) / 2
        v, s, ox, oy = register(sub, want, (c['at'][0] * fx - x0, c['at'][1] * fy - y0), sc)
        m = DA.reduce_affine_premult(sub, 1 / s, (-ox / s, -oy / s), W, H, K)
        rim = [int((e > 100).sum()) for e in (m[0, :, 3], m[-1, :, 3], m[:, 0, 3], m[:, -1, 3])]
        if any(rim): print('   CLIPPED top,bottom,left,right texels', rim)
        acc, neu = split_magenta(m)
        d = os.path.join(P.OUT, 'fitted', '%s_%s%d%s' % (c['name'], c['th'], c['frame'], tag)); os.makedirs(d, exist_ok=True)
        Image.fromarray(neu).save(os.path.join(d, 'master4x.png'))
        Image.fromarray(acc).save(os.path.join(d, 'accent4x.png'))
        json.dump(dict(c, score=v, reg=[s, ox, oy], nominal=sc, source=os.path.basename(raw)), open(os.path.join(d, 'fit.json'), 'w'))
        print('%s %s%d score %.3f scale x%.3f shift %.1f,%.1f px accent %.1f%%' % (c['name'], c['th'], c['frame'], v, s / sc,
              (ox - (c['at'][0] * fx - x0)) / sc, (oy - (c['at'][1] * fy - y0)) / sc, 100 * (acc > 127).sum() / max(1, (neu[..., 3] > 127).sum())))


if __name__ == '__main__':
    fit(*sys.argv[1:])
