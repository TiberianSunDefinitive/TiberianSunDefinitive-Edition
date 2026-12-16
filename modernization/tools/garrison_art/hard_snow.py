"""hard_snow.py KEY ...          : "hard snow" input sheet G/inputs/h_<KEY>_small.png (wave 3800, owner-5)
   hard_snow.py --merge KEY DIR OUT : the new drawing (fit.py folder) only where the sheet was changed, the old drawing everywhere else

Why: the sprite's lilac frost noise was a blur in the r_ sheets and came back as marbled clouds, wax and horns. Here the base is the
finished drawing (its walls, windows and props are right); only what was wrong is replaced, and nothing in the replacement is soft:
roofs become ONE flat tone (optionally with courses of shingles), bright snow of the sprite becomes a few hard-edged off-white patches
with a shaded lower side. Faint frost is dropped.

HARD[KEY], all places in master4x pixels of the base drawing, applied in this order:
  base    folder (default G/trial/<KEY>_ice)
  clean   polygons: snow-coloured pixels in them are filled from the wall around (horns, lilac icicles, smears)
  fill    polygons: everything in them is filled from around (a torn strip, a lost coil)
  blue    polygons: background
  copy    (polygon, dx, dy): the drawing from (x-dx, y-dy) is put into the polygon
  paint   (colour, polygon) or (colour, line, width)
  roofs   dict(poly, tone, thr, min, course=(slope, height, length)): thr = limit on the sprite's smoothed blue channel above which it is snow,
          lower = more snow; min = smallest patch in sprite pixels (6)
  keep    polygons on the roofs that stay as drawn (boxes, timber, stones)
  hole    (colour, polygon) painted after the roofs, before the snow: holes
  snow    polygons of snow set by hand; nosnow: polygons where the automatic roof snow is left out
  over    like paint, last
For --merge: take / leave polygons (more / less of the new drawing), despill (rest of the blue key), mend (small spots filled from around),
ice (x, y, length, light: a single icicle), dim (polygon, factor: a plane that is too light for a black gap), patch (polygon, dx, dy: the result itself from (x-dx, y-dy))
"""
import json, os, sys
import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
G = P.OUT + '/'; S = 3; WHITE = (226, 231, 236); SHADE = (150, 163, 182)
HARD = {}
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'hard_snow_keys.py'), encoding='utf8').read())


def poly(p, w, h, s=1, width=0):
    if len(p) == 4 and not width: p = (p[0], p[1], p[2], p[1], p[2], p[3], p[0], p[3])
    im = Image.new('L', (w * s, h * s), 0); d = ImageDraw.Draw(im); q = [(p[i] * s, p[i + 1] * s) for i in range(0, len(p), 2)]
    if width: d.line(q, fill=255, width=max(1, round(width * s)), joint='curve')
    else: d.polygon(q, fill=255)
    return np.asarray(im) > 0


def patches(sprite, w, h, thr, least):
    """Sprite snow -> hard, smooth-edged masks at S x master4x."""
    b = sprite[..., 2].astype(np.float32); on = sprite[..., 3] > 0
    i = ndi.distance_transform_edt(~on, return_indices=True)[1]; b = ndi.gaussian_filter(b[i[0], i[1]], .75)
    u = cv2.GaussianBlur(cv2.resize(b, (w * S, h * S), interpolation=cv2.INTER_CUBIC), (0, 0), 1.9 * S)
    rng = np.random.default_rng(11)                        # a torn edge, not a cut-out: fine unevenness of the limit at three sizes
    for sg, am in ((.9, 4), (2.2, 6), (5, 3)):
        n = ndi.gaussian_filter(rng.normal(size=(h, w)), sg); u = u + cv2.resize((n / n.std() * am).astype(np.float32), (w * S, h * S), interpolation=cv2.INTER_CUBIC)
    m = (u > thr).astype(np.uint8); e = lambda r: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * round(r * S) + 1,) * 2)
    m = cv2.morphologyEx(cv2.morphologyEx(m, cv2.MORPH_OPEN, e(2.6)), cv2.MORPH_CLOSE, e(2.2))      # no legs, necks or curls: patches must not read as figures
    out = np.zeros_like(m); px = (4 * S) ** 2
    for c, hi in zip(*[(lambda a: (a[0], a[1][0] if a[1] is not None else []))(cv2.findContours(m, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE))][0]):
        if cv2.contourArea(c) < least * px * (1.5 if hi[3] >= 0 else 1): continue      # specks, pinholes
        cv2.fillPoly(out, [cv2.approxPolyDP(c, .35 * S, True)], 0 if hi[3] >= 0 else 1)
    return out > 0


def lay(c, m, rng, base=None):
    """Snow of a hand's thickness: off-white top, blue-grey side along the lower edge, thin dark line of contact."""
    up = lambda q, d: np.vstack([q[d:], np.zeros((d, q.shape[1]), bool)]); t = round(1.7 * S)
    below = np.vstack([np.zeros((S, m.shape[1]), bool), m[:-S]]) & ~m; c[below & (c.sum(-1) > 0)] *= .62
    n = cv2.resize(ndi.gaussian_filter(rng.normal(size=(m.shape[0] // S, m.shape[1] // S)), .7), m.shape[::-1]).astype(np.float32); n = n / n.std() * 2.5
    c[m] = (np.array(WHITE, np.float32) + n[..., None])[m]; side = m & ~up(m, t); c[side] = (np.array(SHADE, np.float32) + n[..., None])[side]


def build(k):
    o = HARD[k]; name, t = k.split('_'); d = o.get('base', G + 'trial/%s_ice' % k); f = json.load(open(d + '/fit.json'))
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA')).copy(); a = np.asarray(Image.open(d + '/accent4x.png').convert('L'), np.float32)[..., None] / 255
    h, w = a.shape[:2]; touched = np.zeros((h * S, w * S), bool); rng = np.random.default_rng(7)
    b, _ = P.body(name, t[0], int(t[1:])); sp = P.crop(b, (b.shape[1] // 2, b.shape[0] // 2), f['box'], 0)
    big = lambda q: cv2.resize(q.astype(np.uint8), (w * S, h * S), interpolation=cv2.INTER_NEAREST) > 0
    rgb = m[..., :3].copy(); solid = m[..., 3] > 128; z = np.zeros((h, w), bool)
    L = rgb @ np.array([.3, .59, .11]); cold = (rgb[..., 2].astype(int) - rgb[..., 0] > o.get('cold', 9)) & (L > 45) | (L > o.get('light', 195))
    for p in o.get('clean', []): z |= ndi.binary_dilation(poly(p, w, h) & cold, iterations=2) & poly(p, w, h)
    for p in o.get('fill', []): z |= poly(p, w, h)
    z &= a[..., 0] < .1
    if z.any():
        i = ndi.distance_transform_edt(~solid, return_indices=True)[1]; src = rgb[i[0], i[1]]
        rgb = cv2.inpaint(src, z.astype(np.uint8), 3, cv2.INPAINT_TELEA); touched |= big(z)
    for p, dx, dy in o.get('copy', []):
        q = poly(p, w, h); rgb[q] = np.roll(rgb, (dy, dx), (0, 1))[q]; touched |= big(q)
    al = m[..., 3:].astype(np.float32) / 255; c = rgb * (1 - a) + a * rgb / 200 * np.array([255, 0, 255.])
    base = cv2.resize((c * al + np.array(P.BLUE) * (1 - al)).clip(0, 255).astype(np.float32), (w * S, h * S), interpolation=cv2.INTER_CUBIC); c = base.copy()
    def paint(items):
        for it in items:
            q = poly(it[1], w, h, S, it[2] if len(it) > 2 else 0); n = rng.normal(size=q.shape) * 3; c[q] = (np.array(it[0], np.float32) + n[..., None])[q]; touched[q] = True
    for p in o.get('blue', []): q = poly(p, w, h, S); c[q] = P.BLUE; touched[q] = True
    paint(o.get('paint', []))
    keep = np.zeros_like(touched)
    for p in o.get('keep', []): keep |= poly(p, w, h, S)
    auto = np.zeros_like(touched); yy, xx = np.mgrid[:h * S, :w * S].astype(np.float32) / S
    for r in o.get('roofs', []):
        q = poly(r['poly'], w, h, S) & ~keep; n = ndi.gaussian_filter(rng.normal(size=q.shape), S * .5); n = n / n.std() * 3.5; v = np.ones(q.shape, np.float32)
        if 'course' in r:                                   # shingles: straight rows, staggered joints, no two quite the same tone
            sl, ch, ln = r['course'][:3]; lean = r['course'][3] if len(r['course']) > 3 else 0; u = yy - sl * xx; row = np.floor(u / ch); fr = u - row * ch
            s = (xx - lean * (yy - sl * xx)) / ln + (row % 2) * .5; col = np.floor(s); e = (s - col) * ln; v = .93 + .14 * ((np.sin(row * 12.9898 + col * 78.233) * 43758.5453) % 1)
            v[fr > ch - 1.1] *= .55; v[e < .7] *= .72
        tone = np.array(r['tone'], np.float32); c[q] = (tone * v[..., None] + n[..., None])[q]; touched[q] = True
        auto |= patches(sp, w, h, r.get('thr', 165), r.get('min', 6)) & q
        e = np.asarray(Image.fromarray(poly(r['poly'], w, h, S)).resize((w // 4, h // 4), Image.BOX)); s = sp[..., 2][:e.shape[0], :e.shape[1]][e]
        print(k, 'roof: sprite over limit %.0f %%, sheet %.0f %%' % (100 * (s > r.get('thr', 165)).mean(), 100 * (auto & q).sum() / q.sum()))
    paint(o.get('hole', []))
    for p in o.get('nosnow', []): auto &= ~poly(p, w, h, S)
    for it in o.get('hole', []): auto &= ~poly(it[1], w, h, S)
    if auto.any(): lay(c, auto, rng)
    for p in o.get('snow', []):
        q = poly(p, w, h, S); n = ndi.gaussian_filter(rng.normal(size=q.shape), 2.2 * S); thick = ndi.distance_transform_edt(q).max() / S
        q = ndi.distance_transform_edt(q) - ndi.distance_transform_edt(~q) + n / n.std() * min(1.1, thick * .18) * S > 0      # torn edge here too
        lay(c, q, rng); touched[q] = True
    paint(o.get('over', []))
    mj = json.load(open(G + 'inputs/r_%s.json' % k)); x, y, cw, chh = mj['cells'][0]['at']
    im = Image.new('RGB', (P.GW, P.GH), P.BLUE); im.paste(Image.fromarray(c.clip(0, 255).astype(np.uint8)).resize((cw, chh), Image.LANCZOS), (x, y))
    json.dump(mj, open(G + 'inputs/h_%s.json' % k, 'w')); im.resize((1168, 876), Image.LANCZOS).save(G + 'inputs/h_%s_small.png' % k)
    Image.fromarray((cv2.resize(touched.astype(np.uint8) * 255, (w, h), interpolation=cv2.INTER_AREA) > 0).astype(np.uint8) * 255).save(G + 'inputs/h_%s_mask.png' % k)


def merge(k, d, out):
    o = HARD[k]; old = o.get('base', G + 'trial/%s_ice' % k); R = lambda x, n: np.asarray(Image.open(x + '/' + n).convert('RGBA' if n[0] == 'm' else 'L'), np.float32)
    A, B, aa, ba = R(old, 'master4x.png'), R(d, 'master4x.png'), R(old, 'accent4x.png'), R(d, 'accent4x.png'); h, w = aa.shape
    q = np.asarray(Image.open(G + 'inputs/h_%s_mask.png' % k)) > 0; q = ndi.binary_dilation(q, iterations=o.get('grow', 3))
    for p in o.get('take', []): q |= poly(p, w, h)
    for p in o.get('leave', []): q &= ~poly(p, w, h)
    e = np.clip(ndi.gaussian_filter(q.astype(np.float32), 1.0), 0, 1)[..., None]
    al = A[..., 3:] * (1 - e) + B[..., 3:] * e; C = (A[..., :3] * A[..., 3:] * (1 - e) + B[..., :3] * B[..., 3:] * e) / np.maximum(al, 1); e = e[..., 0]
    for p in o.get('despill', []):                          # rest of the blue key in the old drawing
        z = poly(p, w, h) & (C[..., 2] - np.maximum(C[..., 0], C[..., 1]) > 14); L = C @ np.array([.35, .6, .05]); C[z] = np.clip(L[z][:, None] * np.array([1., 1.04, 1.1]) + 12, 0, 255)
    for p in o.get('mend', []):                             # a small spot filled from around it
        i = ndi.distance_transform_edt(al[..., 0] < 200, return_indices=True)[1]; C = cv2.inpaint(C[i[0], i[1]].clip(0, 255).astype(np.uint8), poly(p, w, h).astype(np.uint8), 3, cv2.INPAINT_TELEA).astype(np.float32) * poly(p, w, h)[..., None] + C * ~poly(p, w, h)[..., None]
    for p, v in o.get('dim', []): C *= 1 - (1 - v) * ndi.gaussian_filter(poly(p, w, h).astype(np.float32), .7)[..., None]
    for p, dx, dy in o.get('patch', []):                    # in order: the picture from (x-dx, y-dy) into the polygon (a timber foot from the timber above)
        z = poly(p, w, h); C[z] = np.roll(C, (dy, dx), (0, 1))[z]
    part = 100 * q.mean()
    for x, y, n, lit in o.get('ice', []):                   # single icicles by hand: root, length, light; same body as icicles.py
        v, u = np.mgrid[int(y) * 6:int(y + n + 2) * 6, int(x - 6) * 6:int(x + 7) * 6] / 6 + 1 / 12
        t = (v - y) / n; hw = np.clip(1.7 + n * .075, 1.9, 4) / 2 * (1 - t.clip(0, 1)) ** .72 * (1 + .1 * np.sin(t * n * .75 + x)) + .22; q = (u - x - .25 * np.sin(t * 2.2 + x)) / hw
        val = 150 + 90 * np.exp(-((q + .5) / .3) ** 2) - 38 * np.exp(-((q - .15) / .35) ** 2) + 26 * np.exp(-((q - .72) / .2) ** 2) + 30 * (t > .86)
        f_ = (.5 + .38 * np.abs(q) ** 1.5 + .2 * np.exp(-((q + .5) / .3) ** 2)).clip(0, .95) * ((np.abs(q) < 1) & (t >= 0) & (t <= 1)); sh = (f_.shape[0] // 6, 6, f_.shape[1] // 6, 6)
        E = f_.reshape(sh).mean((1, 3)); V = (f_ * val).reshape(sh).mean((1, 3)) / np.maximum(E, 1e-4) * lit; y0, x0 = int(y), int(x - 6); z = np.s_[y0:y0 + E.shape[0], x0:x0 + E.shape[1]]
        E = E * (np.maximum(aa, ba)[z] < 40); C[z] = C[z] * (1 - E[..., None]) + (E * V)[..., None] * np.array([.94, 1., 1.06])
    os.makedirs(out, exist_ok=True); Image.fromarray(np.dstack([C, al]).round().clip(0, 255).astype(np.uint8)).save(out + '/master4x.png')
    Image.fromarray((aa * (1 - e) + ba * e).round().astype(np.uint8)).save(out + '/accent4x.png')
    f = json.load(open(d + '/fit.json')); f['hard_snow'] = dict(base=old, drawing=f['source']); json.dump(f, open(out + '/fit.json', 'w')); print(out, 'new part %.0f %%' % part)


if __name__ == '__main__':
    if sys.argv[1] == '--merge': merge(*sys.argv[2:5])
    else: [build(k) for k in sys.argv[1:]]
