"""pack_garrison.py: the garrisoned building art as the game loads it (code/building.cpp, garrison art).

    py -I pack_garrison.py                  every G/fitted/<NAME>_<T|A>0 (+ _<T|A>1 = damaged) -> G/packed/<NAME>_G<T|A>.SHP + .TC32
    py -I pack_garrison.py CITY03 ABAN02    these types only
    py -I pack_garrison.py --sheet          only the check sheet G/proof/flags_all.png (every banner, GDI and Nod)
    --out DIR   another output folder       --scale N   texels per game pixel of the .TC32 (default 4)

Safe to run again at any time: every file is made from the drawings as they are now, and written only if it changed.

Frames of both files (GarrisonLook::ArtFrameType in code/garrisonlook.h):
  0 body, 1 damaged body, then the banner marks of the intact cloth: 2 GDI black, 3 GDI white, 4 Nod black, 5 Nod white,
  6..9 the same for the damaged cloth. A frame that does not exist is empty; the engine then keeps the old look for it.
Canvas: centred on the building's draw point. Accent = house colour. The .SHP is the 8-bit stand-in (unit palette, house
colour on 16..31); the engine needs it for the silhouette, the depth shape and the classic graphics.

Scale: the engine reduces every .TC32 to one texel per game pixel when it loads it (tc_registry.cpp Build, a plain box
average) and shows the file's own texels in the camera zoom (zoomdetail.cpp). Scale 1 has nothing more to show there.

The banner is found in the accent plane, not listed: see find_cloth().
"""
import argparse, json, os, sys, zlib
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFont
from scipy import ndimage as ndi
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
for p in (HERE, os.path.join(TOOLS, 'building_upscale'), os.path.join(TOOLS, 'garrison_accent'), os.path.join(TOOLS, 'batch11')):
    sys.path.insert(0, p)
import proof as R
from tc32_writer import write_tc32
from tslib import write_shp
P, AC = R.P, R.AC
FITTED = os.path.join(P.OUT, 'fitted')
SIDES, INKS = ('GDI', 'NOD'), ('black', 'white')
INK = {'black': (20, 18, 18), 'white': (238, 236, 228)}
FRAMES = 2 + 2 * len(SIDES) * len(INKS)
Q = 16                      # mark texture pixels per pixel of the 4x drawing
MARK = .94                  # cover of the ink
REF = 190.                  # luma of the neutral cloth that stands for the full house colour (proof.paint)


# ------------------------------------------------------------------ the marks
def emblem(side):
    src = os.path.join(P.OUT, 'flags_src')
    if side == 'GDI':
        e = Image.open(os.path.join(src, 'gdi_eagle.png')).convert('RGBA').getchannel('A')
        return e.crop(e.getbbox())
    box = (.28, .15, .72, .85)
    im = np.asarray(Image.open(os.path.join(src, 'nod_flag_ref.png')).convert('RGB'), np.float32)
    H, W = im.shape[:2]
    r = im[int(box[1] * H):int(box[3] * H), int(box[0] * W):int(box[2] * W), 0]
    a = np.clip((r.max() - r) / (r.max() - r.min()), 0, 1)
    e = Image.fromarray((a * 255).astype(np.uint8))
    return e.crop(Image.fromarray(((a > .5) * 255).astype(np.uint8)).getbbox())


_EMB = {}


def texture(side, w, h):
    """The side's layout on a cloth of w x h pixels of the 4x drawing (flag_demo.py, the approved design)."""
    if side not in _EMB:
        _EMB[side] = emblem(side)
    W, H = int(w * Q), int(h * Q)
    t = Image.new('L', (W, H)); d = ImageDraw.Draw(t); tall = h > w * 1.2
    if side == 'GDI':
        g, b = (2.6 * Q * min(1, w / 48.), 2.6 * Q * min(1, w / 48.)) if tall else (1.6 * Q, 1.8 * Q)
        d.rectangle((g, g, W - g, H - g), outline=255, width=int(b)); ew = min(W * (.74 if tall else .56), W - 2 * (g + b + .8 * Q))
    else:
        u = H * (.029 if tall else .036)
        for a, b in ((1.4, 2.5), (3.05, 3.65)) if tall else ((1.0, 2.4), (3.1, 3.8)):
            d.rectangle((0, a * u, W, b * u), fill=255); d.rectangle((0, H - b * u, W, H - a * u), fill=255)
        ew = W * (.80 if tall else .5)
    e = _EMB[side]; eh = ew * e.height / e.width; cap = H * (.68 if side == 'GDI' else .56)
    if eh > cap:
        ew *= cap / eh; eh = cap
    e = e.resize((max(1, int(ew)), max(1, int(eh))), Image.LANCZOS)
    g = Image.new('L', (W, H)); g.paste(e, ((W - e.width) // 2, (H - e.height) // 2))
    t = ImageChops.lighter(t, g)
    return np.asarray(t, np.float32) / 255


# ------------------------------------------------------------------ the cloth
def runs(col):
    """(start, end) of every True run of a 1-D mask."""
    d = np.diff(np.concatenate(([0], col.astype(np.int8), [0])))
    return list(zip(np.nonzero(d == 1)[0], np.nonzero(d == -1)[0]))


def _break(mask):
    """The column where the outline of a patch jumps, top and bottom the same way: two things that only touch. None: one thing."""
    cols = np.nonzero(mask.any(0))[0]
    if len(cols) < 22:
        return None
    top = mask[:, cols].argmax(0); bot = mask.shape[0] - mask[::-1, cols].argmax(0)
    d = lambda v: v[8:].astype(int) - v[:-8]
    t, b = d(top), d(bot)
    k = int(np.argmax(np.minimum(np.abs(t), np.abs(b)) * (t * b > 0)))
    if min(abs(t[k]), abs(b[k])) < 11 or t[k] * b[k] <= 0:
        return None
    return int(cols[k + 4])


def cloth_candidates(acc, luma):
    """Every patch of house colour that could be a cloth, with what tells a cloth from a plate, a door or the roof edge."""
    solid = acc > .5
    H, W = solid.shape
    body = ndi.binary_opening(solid, np.ones((11, 1), bool)) & ndi.binary_opening(solid, np.ones((1, 9), bool))
    lab, n = ndi.label(ndi.binary_opening(body, np.ones((5, 5), bool)))
    # A cloth that touches a plate corner to corner comes as one patch with a broken outline: take such a patch apart.
    for i in range(1, n + 1):
        one = lab == i; at = _break(one)
        if at is not None:
            n += 1; lab[:, at:][one[:, at:]] = n
    # Curvature of the shading: a rivet is a dot, bent both ways; the fold of a cloth is a ridge, bent one way.
    g = lambda o: ndi.gaussian_filter(luma, 1.2, order=o)
    yy, xx, xy = g((2, 0)), g((0, 2)), g((1, 1))
    dot = np.maximum(0, -((yy + xx) / 2 + np.hypot((yy - xx) / 2, xy)))
    out = []
    for i in range(1, n + 1):
        ys, xs = np.nonzero(lab == i)
        if len(xs) < 180:
            continue
        x0, x1 = int(xs.min()), int(xs.max())
        if x1 - x0 < 11 or len(xs) / (x1 - x0 + 1.) < .28 * (x1 - x0 + 1):      # too narrow, or the long edge of a roof
            continue
        # one run per column; a patch that touches another thing above or below keeps the run nearest its middle line
        cols = np.arange(x0, x1 + 1); top = np.zeros(len(cols)); bot = np.zeros(len(cols)); holes = 0
        for k, x in enumerate(cols):
            rr = runs(lab[:, x] == i)
            a, b = max(rr, key=lambda r: r[1] - r[0]) if rr else (0, 0)
            top[k], bot[k] = a, b
            holes += (rr[-1][1] - rr[0][0]) - (b - a) if rr else 0
        hgt = bot - top; med = float(np.median(hgt))
        ok = np.abs(hgt - med) < .22 * med        # leaning side edges, and columns that run on into a neighbour
        if ok.sum() < 9:
            continue
        c = cols[ok] - x0
        t2, b2 = np.polyfit(c, top[ok], 2), np.polyfit(c, bot[ok], 2)
        err = float(np.hypot(np.std(top[ok] - np.polyval(t2, c)), np.std(bot[ok] - np.polyval(b2, c))))
        m = ndi.binary_erosion(lab == i, iterations=3)
        if m.sum() < 60:
            continue
        med_l = max(1., float(np.median(luma[m])))
        m2 = ndi.binary_erosion(lab == i, iterations=2)
        steps = np.abs(luma - ndi.gaussian_filter(luma, 2.5))[m]
        out.append(dict(rivets=float(np.sort(dot[m2])[-max(8, int(m2.sum() * .03)):].mean()) / med_l * 100,
                        x0=x0, x1=x1, w=int(ok.sum()), h=med, top=top, bot=bot, ok=ok, err=err, holes=holes / len(xs),
                        rough=float(np.percentile(steps, 95)) / med_l * 100,
                        fill=len(xs) / max(1., float(hgt[ok].sum())), y=float(ys.mean()), area=len(xs), lab=i, mask=lab == i))
    return out


def find_cloth(key, acc, luma, hint=None):
    """The wall banner: the softest, unbroken patch of house colour, the higher and larger of two alike."""
    cand = cloth_candidates(acc, luma)
    if not cand:
        return None, []
    ys, _ = np.nonzero(acc > .5); lo, hi = ys.min(), ys.max()
    for c in cand:
        c['score'] = (-c['rivets'] * 1.5 - c['rough'] / 25. - 25 * c['holes'] - 1.2 * max(0, c['err'] - 1) - 8 * (c['y'] - lo) / max(1, hi - lo)
                      + 1.1 * np.log2(c['area'] / 400.) + (.8 if c['h'] > c['w'] * 1.15 else 0))
        if hint is not None and c['mask'][max(0, hint[1] - 2):hint[1] + 3, max(0, hint[0] - 2):hint[0] + 3].any():
            c['score'] += 1000
    cand.sort(key=lambda c: -c['score'])
    return cand[0], cand


def mark(cloth, side, acc, luma):
    """The side's marks on the cloth: cover (0..1) and the folds that shade the ink, both at 4x on the drawing's canvas."""
    H0, W0 = acc.shape
    x0, x1, ok = cloth['x0'], cloth['x1'], cloth['ok'].copy()
    good = np.nonzero(ok)[0]
    ok[:] = False; ok[good[1:-1] if len(good) > 12 else good] = True
    xs = np.arange(x0, x1 + 1)
    fit = lambda v: np.polyval(np.polyfit(xs[ok] - x0, v[ok], 2), np.arange(W0).clip(x0, x1) - x0)
    top, bot = fit(cloth['top']), fit(cloth['bot'])
    w, h = x1 - x0 + 1, float(np.mean((bot - top)[x0:x1 + 1]))
    tex = texture(side, w, h)
    S = 4
    yy, xx = np.mgrid[0:H0 * S, x0 * S:(x1 + 1) * S]; yy = (yy + .5) / S; xx = (xx + .5) / S
    c = np.arange(W0) + .5; tp, bt = np.interp(xx, c, top), np.interp(xx, c, bot)
    v, u = (yy - tp) / (bt - tp) * tex.shape[0], (xx - x0) * Q
    big = ndi.map_coordinates(ndi.gaussian_filter(tex, Q / S / 2), [v, u], order=1, cval=0)
    a = np.zeros((H0, W0), np.float32)
    a[:, x0:x1 + 1] = big.reshape(H0, S, w, S).mean((1, 3))
    inside = ndi.gaussian_filter(ndi.binary_dilation(cloth['mask'], iterations=3).astype(np.float32), .8)
    a *= acc * inside * MARK
    med = float(np.median(luma[ndi.binary_erosion(cloth['mask'], iterations=3)]))
    return a, np.clip(luma / med, .55, 1.08)


# ------------------------------------------------------------------ drawing -> frames
def ramp_luma(l):
    """The luma at which the engine's house ramp (scheme.cpp Build_Light_Converter: value = cos(20 + 14/3 i) of the colour at
    ramp step i, read at step 15 (1 - Y / 255)) shows the share l / REF of the house colour."""
    v = np.clip(l / REF, 0, .94)
    return np.clip(255 * (1 - (np.degrees(np.arccos(v)) - 20) / (14 / 3.) / 15.), 0, 255)


def load(key):
    d = os.path.join(FITTED, key)
    m = np.asarray(Image.open(os.path.join(d, 'master4x.png')).convert('RGBA'), np.float32)
    a = np.asarray(Image.open(os.path.join(d, 'accent4x.png')).convert('L'), np.float32) / 255
    j = json.load(open(os.path.join(d, 'fit.json')))
    W, H = j['box'][2] - j['box'][0], j['box'][3] - j['box'][1]
    assert m.shape[:2] == a.shape == (H * 4, W * 4), key + ': the drawing is not four times its box'
    return m, a, j


def reduce_(rgb, alpha, planes, n):
    """Box average over n x n, colour and planes weighted by the cover, as the engine reduces a sidecar."""
    h, w = alpha.shape[0] // n, alpha.shape[1] // n
    box = lambda v: v.reshape(h, n, w, n, *v.shape[2:]).mean((1, 3))
    a = box(alpha); s = np.maximum(a, 1e-6)
    return box(rgb * alpha[..., None]) / s[..., None], a, [box(p * alpha) / s for p in planes]


class Pal:
    """Nearest entry of the theatre's unit palette outside the house ramp, the clear entry and the entries that ignore the light."""
    def __init__(self, th):
        self.idx = np.array([i for i in range(1, 240) if not 16 <= i <= 31])
        self.rgb = np.array(AC.THEATER[th]['unit'], np.float32)[self.idx]
        self.w = np.sqrt(np.array([.30, .50, .20], np.float32))

    def nearest(self, rgb):
        f = rgb.reshape(-1, 3)
        out = np.empty(len(f), np.uint8)
        for k in range(0, len(f), 20000):
            d = ((f[k:k + 20000, None] - self.rgb[None]) * self.w) ** 2
            out[k:k + 20000] = self.idx[d.sum(-1).argmin(1)]
        return out.reshape(rgb.shape[:2])


def ramp_index(y):
    return (16 + np.clip(np.round((255 - y) * 15 / 255.), 0, 15)).astype(np.uint8)


def place(v, at, size, n):
    """A picture of the box on the centred canvas, both in n texels per game pixel."""
    out = np.zeros((size[1] * n, size[0] * n) + v.shape[2:], np.uint8)
    out[at[1] * n:at[1] * n + v.shape[0], at[0] * n:at[0] * n + v.shape[1]] = v
    return out


def crop(idx, radar):
    ys, xs = np.nonzero(idx)
    if len(xs) == 0:
        return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=b'')
    x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
    return dict(x=int(x0), y=int(y0), w=int(x1 - x0), h=int(y1 - y0), flags=3, color=tuple(int(v) for v in radar) + (0,), res=0,
                pix=idx[y0:y1, x0:x1].tobytes())


def hints():
    """Per-drawing help for find_cloth, {key: [x, y]} in pixels of the 4x drawing; only where the search is wrong."""
    f = os.path.join(P.OUT, 'banner_hints.json')
    return json.load(open(f)) if os.path.isfile(f) else {}


def analyse(key):
    m, acc, j = load(key)
    luma = m[..., :3] @ np.array([.299, .587, .114], np.float32)
    h = hints()
    if key in h and h[key] is None:
        return m, acc, j, luma, None, []
    cloth, cand = find_cloth(key, acc, luma, h.get(key))
    return m, acc, j, luma, cloth, cand


def pack(name, th, out, scale):
    keys = [k if os.path.isdir(os.path.join(FITTED, k)) else None for k in ('%s_%s0' % (name, th), '%s_%s1' % (name, th))]
    parts = [analyse(k) if k else None for k in keys]
    boxes = [p[2]['box'] for p in parts if p]
    W = 2 * max(max(-b[0], b[2]) for b in boxes); H = 2 * max(max(-b[1], b[3]) for b in boxes)
    pal = Pal(th); shp, tc, note = [None] * FRAMES, [None] * FRAMES, []
    none = np.zeros((1, 1), np.uint8)
    for f in range(FRAMES):
        shp[f], tc[f] = crop(none, (0, 0, 0)), {'empty': True}
    for state, part in enumerate(parts):
        if part is None:
            continue
        m, acc, j, luma, cloth, _ = part
        at = (W // 2 + j['box'][0], H // 2 + j['box'][1])
        # Under the house colour the picture holds only a brightness: put it where the engine's ramp shows it as drawn.
        grey = ramp_luma(luma)[..., None]
        rgb = m[..., :3] * (1 - acc[..., None]) + grey * acc[..., None]

        def frame(number, rgb, alpha, accent, cut, index):
            c, a, (k,) = reduce_(rgb, alpha, [accent], 4 // scale)
            u8 = lambda v: np.clip(np.round(v), 0, 255).astype(np.uint8)
            a8 = u8(a * 255)
            tc[number] = {'rgba': place(np.dstack([u8(c), a8]), at, (W, H), scale), 'accent': place(np.where(a8 > 0, u8(k * 255), 0).astype(np.uint8), at, (W, H), scale)}
            c, a, (k,) = reduce_(rgb, alpha, [accent], 4)
            idx = np.where(a >= cut, index(c, a, k), 0).astype(np.uint8)
            w = a >= cut
            radar = c[w].mean(0) if w.any() else (0, 0, 0)
            tc[number]['radar'] = radar
            shp[number] = crop(place(idx, at, (W, H), 1), radar)

        ylum = lambda c: c @ np.array([.299, .587, .114], np.float32)
        frame(state, rgb, m[..., 3] / 255, acc, .5, lambda c, a, k: np.where(k >= .5, ramp_index(ylum(c)), pal.nearest(c)))
        if cloth is None:
            note.append('no banner found'); continue
        for s, side in enumerate(SIDES):
            cover, fold = mark(cloth, side, acc, luma)
            cover = cover * m[..., 3] / 255
            for i, ink in enumerate(INKS):
                rgbi = np.array(INK[ink], np.float32) * fold[..., None]
                soft = 27 if ink == 'black' else 16       # the half-covered edge takes a dark or light step of the house ramp
                frame(2 + state * 4 + s * 2 + i, rgbi, cover, np.zeros_like(cover), .22,
                      lambda c, a, k: np.where(a >= .5, pal.nearest(c), soft))
    base = os.path.join(out, '%s_G%s' % (name, th))
    tmp = base + '.tmp'
    write_shp(tmp, W, H, shp); sb = open(tmp, 'rb').read()
    write_tc32(tmp, W, H, scale, tc, sb, os.path.basename('UNITTEM.PAL' if th == 'T' else 'UNITSNO.PAL')); tb = open(tmp, 'rb').read()
    os.remove(tmp)
    changed = False
    for ext, b in (('.SHP', sb), ('.TC32', tb)):
        if not os.path.isfile(base + ext) or open(base + ext, 'rb').read() != b:
            open(base + ext, 'wb').write(b); changed = True
    return dict(file=os.path.basename(base), canvas=[W, H], damaged=parts[1] is not None, bytes=len(sb) + len(tb), changed=changed, note=note,
                banner=[None if p is None or p[4] is None else [p[4]['x0'], int(p[4]['y']), p[4]['x1'], int(p[4]['h'])] for p in parts])


# ------------------------------------------------------------------ check sheet
def sheet(keys, path, debug=False):
    font = ImageFont.truetype('arialbd.ttf', 15); cells = []
    for key in keys:
        m, acc, j, luma, cloth, cand = analyse(key); g = AC.THEATER[j['th']]['ground']; row = []
        if cloth is None:
            continue
        ys, xs = np.nonzero(cloth['mask']); p = 14
        box = (max(0, xs.min() - p), max(0, ys.min() - p), min(acc.shape[1], xs.max() + p), min(acc.shape[0], ys.max() + p))
        for side, col in (('GDI', R.GOLD), ('NOD', R.RED)):
            img, _ = R.paint(key, col); cover, fold = mark(cloth, side, acc, luma)
            o = img.astype(np.float32); a = cover[..., None]
            o[..., :3] = o[..., :3] * (1 - a) + np.array(INK['black'], np.float32) * fold[..., None] * a
            c = R.over(np.clip(o, 0, 255).astype(np.uint8), g).crop(box); z = min(3, 220 / c.width, 330 / c.height)
            row.append(c.resize((int(c.width * z), int(c.height * z)), Image.LANCZOS))
        im = Image.new('RGB', (sum(c.width for c in row) + 4, row[0].height + 20), (20, 20, 24)); x = 0
        for c in row:
            im.paste(c, (x, 20)); x += c.width + 4
        t = key + (' %.1f %.1f' % (cand[0]['score'], cand[1]['score'] if len(cand) > 1 else -99) if debug else '')
        ImageDraw.Draw(im).text((3, 2), t, font=font, fill=(235, 235, 235)); cells.append(im)
    W = 2000; x = y = h = 0; pos = []
    for c in cells:
        if x + c.width > W:
            x = 0; y += h; h = 0
        pos.append((x, y)); x += c.width + 8; h = max(h, c.height + 8)
    o = Image.new('RGB', (W, y + h))
    for c, q in zip(cells, pos):
        o.paste(c, q)
    o.save(path); print(path, o.size, len(cells), 'banners')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('names', nargs='*'); ap.add_argument('--out', default=os.path.join(P.OUT, 'packed'))
    ap.add_argument('--scale', type=int, default=4, choices=(1, 2, 4)); ap.add_argument('--sheet', action='store_true')
    ap.add_argument('--debug', action='store_true')
    o = ap.parse_args()
    keys = sorted(k for k in os.listdir(FITTED) if len(k.split('_')) == 2 and k[-2:] in ('T0', 'A0', 'T1', 'A1'))
    if o.names:
        keys = [k for k in keys if k.split('_')[0] in o.names]
    if not o.sheet:
        os.makedirs(o.out, exist_ok=True); total = 0; failed = []
        for name, th in sorted({(k.split('_')[0], k.split('_')[1][0]) for k in keys}):
            try:
                r = pack(name, th, o.out, o.scale)
            except Exception as e:             # a drawing that is being replaced at this moment: the next run takes it
                failed.append('%s_%s: %s' % (name, th, e)); continue
            total += r['bytes']; print(json.dumps(r))
        print('%d bytes' % total, '; failed: ' + ' | '.join(failed) if failed else '; all packed')
    if o.sheet or not o.names:
        sheet(keys, os.path.join(P.OUT, 'proof', 'flags_all.png'), o.debug)
