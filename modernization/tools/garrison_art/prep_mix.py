"""prep_mix.py SHEET COLSxROWS NAME:TH:FRAME ...: one clean layout picture for the redraw.

Building = the sprite without its pixel grid (destair.py) plus a little fine grain, so that bare walls do not read as paint.
Objects  = cut from the garrison art already drawn: what stands outside the sprite, what differs from it, thin things
           (poles, lamp posts, antennas). They carry no stair-steps. An image model copies every step it is shown,
           whatever it is told, so nothing with steps may be in any of its pictures.
"""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, prep_clean as C
from mix_options import OPTIONS


def objects(o, m, acc):
    """Mask 0..1 at 4x: take the drawn art here."""
    K = 4; H, W = o.shape[0] * K, o.shape[1] * K
    sil = np.repeat(np.repeat(o[..., 3] > 0, K, 0), K, 1)
    al = m[..., 3] > 90
    body = np.asarray(Image.fromarray(o[..., :3]).resize((W, H), Image.BICUBIC), np.float32)
    g = lambda a: ndi.gaussian_filter(a, (9, 9, 0) if a.ndim == 3 else 9)
    both = (sil & al).astype(np.float32); w = g(both) + 1e-3
    dif = np.abs(g(m[..., :3].astype(np.float32) * both[..., None]) - g(body * both[..., None])).sum(-1) / w
    ys = np.nonzero(sil.any(1))[0]; yy = np.arange(H)[:, None]
    colfoot = H - np.argmax(sil[::-1], 0)                                   # lowest sprite row in each column
    low = (yy > colfoot[None] - 26 * K) & sil.any(0)[None]                   # ground floor: where plates and planks are
    changed = ndi.binary_opening((dif > 42) & low, iterations=3)
    changed = ndi.binary_dilation(changed, iterations=1) & al
    outside = al & ~ndi.binary_dilation(sil, iterations=3)
    lab, n = ndi.label(outside); keep = np.bincount(lab.ravel()) > 60; keep[0] = False
    outside = ndi.binary_dilation(keep[lab], iterations=5) & al
    thin = sil & ~ndi.binary_dilation(ndi.binary_opening(np.pad(o[..., 3] > 0, 8), np.ones((7, 7)))[8:-8, 8:-8].repeat(K, 0).repeat(K, 1), iterations=2)
    paint = acc > 110
    return ndi.gaussian_filter((changed | outside | (ndi.binary_dilation(thin, iterations=3) & al) | (paint & al)).astype(np.float32), .8)


def area(polys, at):
    """Soft mask 0..1 over the cell for polygons in small-sheet pixels (mix_options.py)."""
    x, y, w, h = at; im = Image.new('L', (w, h), 0); d = ImageDraw.Draw(im)
    for p in polys:
        if len(p) == 4: p = (p[0], p[1], p[2], p[1], p[2], p[3], p[0], p[3])
        d.polygon([(2 * p[i] - x, 2 * p[i + 1] - y) for i in range(0, len(p), 2)], fill=255)
    return ndi.gaussian_filter(np.asarray(im, np.float32) / 255, 1.2)[..., None]


def strokes(cell, items, at, rng):
    """Hard-edged guide shapes over the cell (mix_options.py 'paint' and 'over'): (colour, points) = filled polygon,
    (colour, points, width) = line. Small-sheet pixels, drawn 3x and reduced, so every edge is straight and has no steps."""
    x, y, w, h = at; S = 3
    for it in items:
        col, p = np.array(it[0], np.float32), it[1]; im = Image.new('L', (w * S, h * S), 0); d = ImageDraw.Draw(im)
        q = [((2 * p[i] - x) * S, (2 * p[i + 1] - y) * S) for i in range(0, len(p), 2)]
        if len(it) > 2: d.line(q, fill=255, width=max(1, round(it[2] * 2 * S)), joint='curve')
        else: d.polygon(q, fill=255)
        e = np.asarray(im.resize((w, h), Image.LANCZOS), np.float32)[..., None] / 255
        if tuple(it[0]) != tuple(P.BLUE):
            n = ndi.gaussian_filter(rng.normal(size=(h, w)), .9); col = col + (n / n.std() * 3)[..., None]
        cell = cell * (1 - e) + col * e
    return cell


def main(a):
    cols, rows = map(int, a[1].split('x')); P.smooth = C.smooth
    P.prep(a[0], a[2:], cols, rows)
    js = os.path.join(P.OUT, 'inputs', a[0] + '.json'); meta = json.load(open(js)); png = os.path.join(P.OUT, 'inputs', a[0] + '_1_art.png')
    s = np.asarray(Image.open(png), np.float32).copy(); rng = np.random.default_rng(7)
    blue = np.array(P.BLUE, np.float32)
    for c in meta['cells']:
        d = os.path.join(P.OUT, 'fitted', '%s_%s%d' % (c['name'], c['th'], c['frame'])); box = c['box']
        m = np.asarray(Image.open(d + '/master4x.png'), np.float32); k = np.asarray(Image.open(d + '/accent4x.png'), np.float32)
        assert json.load(open(d + '/fit.json'))['box'] == box
        b, _ = P.body(c['name'], c['th'], c['frame']); o = P.crop(b, (b.shape[1] // 2, b.shape[0] // 2), box, 0)
        op = OPTIONS.get('%s_%s%d' % (c['name'], c['th'], c['frame']), {}) if cols * rows == 1 else {}
        if 'plain' in op:                          # stray scraps of house colour in the drawn art
            e = area(op['plain'], c['at'])[..., 0] * 255; e = np.asarray(Image.fromarray(e.astype(np.uint8)).resize((k.shape[1], k.shape[0]), Image.LANCZOS), np.float32) / 255
            k = k * (1 - e)
        t = objects(o, m, k); paint = k > 110
        if op.get('fill'): t = np.maximum(t, ndi.gaussian_filter((ndi.binary_fill_holes(paint) & (m[..., 3] > 90)).astype(np.float32), .8))
        kk = k[..., None] / 255
        rgb = m[..., :3] * (1 - kk) + kk * m[..., :3] / 200 * np.array([255, 0, 255.]); al = m[..., 3:] / 255
        rgb = np.clip(rgb * al + blue * (1 - al), 0, 255)
        x, y, w, h = c['at']
        up = lambda v: np.asarray(Image.fromarray(np.clip(v, 0, 255).astype(np.uint8)).resize((w, h), Image.LANCZOS), np.float32)
        cell = s[y:y + h, x:x + w]
        isb = np.abs(cell - blue).sum(-1) < 60
        n = ndi.gaussian_filter(rng.normal(size=(h, w)), .9); n = n / n.std() * 3
        cell = np.where(isb[..., None], cell, cell + n[..., None])
        q = up(t * 255)[..., None] / 255; alpha = up(m[..., 3])[..., None] / 255
        if 'sprite' in op: e = area(op['sprite'], c['at']); q = q * (1 - e) + e * up(ndi.binary_dilation(paint, iterations=1) * 255.)[..., None] / 255
        if 'art' in op: q = np.maximum(q, area(op['art'], c['at']) * alpha)
        if 'bare' in op: q = q * (1 - area(op['bare'], c['at']))
        if 'clear' in op: e = area(op['clear'], c['at']) * (1 - alpha); cell = cell * (1 - e) + blue * e
        if 'paint' in op: cell = strokes(cell, op['paint'], c['at'], rng)
        top = up(rgb)
        if 'paint' in op:                          # over painted ground the prop edges must not carry the blue they were cut with
            f = np.clip((np.abs(cell - blue).sum(-1, keepdims=True) - 40) / 80, 0, 1) * (alpha < .995)
            raw = m[..., :3] * (1 - kk) + kk * m[..., :3] / 200 * np.array([255, 0, 255.]); i = ndi.distance_transform_edt(m[..., 3] < 200, return_indices=True)[1]
            top = top * (1 - f) + up(raw[i[0], i[1]]) * f; q = q * (1 - f) + q * alpha * f
        for poly, lim, col in op.get('lift', []):
            e = area([poly], c['at'])[..., 0] * np.clip((lim - top.mean(-1)) / 8, 0, 1); e = ndi.gaussian_filter(e, .7)[..., None]
            top = top * (1 - e) + np.array(col, np.float32) * e
        out = cell * (1 - q) + top * q
        for poly, dx, dy in op.get('copy', []):
            e = area([poly], c['at']); src = np.roll(out, (-dy, -dx), (0, 1)); out = out * (1 - e) + src * e
        if 'over' in op: out = strokes(out, op['over'], c['at'], rng)
        if 'blue' in op: e = area(op['blue'], c['at']); out = out * (1 - e) + blue * e
        s[y:y + h, x:x + w] = out
    Image.fromarray(np.clip(s, 0, 255).astype(np.uint8)).save(png)


if __name__ == '__main__':
    main(sys.argv[1:])
