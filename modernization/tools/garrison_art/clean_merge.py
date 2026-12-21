"""clean_merge.py KEY[:ATTEMPT] ...: the garrisoned picture without its fortifications (wave 3800, section clean).

Takes raw/c_<KEY>_a<ATTEMPT>.jpg (Gemini's answer to clean_prep.py), lays it over fitted/<KEY> to a fraction of a texel, finds where the
props were, and takes ONLY that area from the new picture, its tone led into the old one at the seam. Every other pixel is the fitted one.
Writes clean/<KEY>/master4x.png, fit.json, mask.png (255 = taken from the new picture) and trial/clean_<KEY>.png (old | new | mask | result).
Per-key options, only where the automatic mask fails: OPT below (texel boxes x0,y0,x1,y1): keep = never replace, take = always replace.
"""
import json, os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, fit as F
import dealias as DA
K = 4
OPT = {'CITY22_T0': dict(take=[(318, 332, 340, 357)],         # board across the small corner window
                         cut=[(180, 267, 188, 274)]),
       'CITY16_T0': dict(take=[(195, 168, 248, 230), (190, 298, 265, 395), (408, 312, 456, 366), (500, 432, 600, 512), (298, 388, 342, 432), (386, 438, 406, 464)], cut=[(346, 436, 356, 447)]),
       'CITY11_T0': dict(take=[(400, 296, 424, 342), (455, 290, 495, 326)]),   # left wood plank tips and corrugated sheet strip left between mask lobes
       'ABAN12_A1': dict(keep=[(440, 88, 490, 240)]),   # original right-hand utility pole shaft omitted by clean redraw
       'CA0002_A0': dict(take=[(382, 260, 455, 305)])}  # thin barbed-wire coil over white snow missed by auto mask


def over(m, bg=110.):
    a = m[..., 3:].astype(np.float32) / 255
    return m[..., :3].astype(np.float32) * a + bg * (1 - a)


def load_new(key, raw, box):
    meta = json.load(open(os.path.join(P.OUT, 'inputs', 'c_%s.json' % key))); c = meta['cells'][0]; assert c['box'] == box
    im = np.asarray(Image.open(raw).convert('RGB')); fx, fy = im.shape[1] / P.GW, im.shape[0] / P.GH
    sub = F.key_all(im); W, H = box[2] - box[0], box[3] - box[1]; s = c['scale'] * (fx + fy) / 2
    return sub, (s, c['at'][0] * fx, c['at'][1] * fy), W, H


def reduce(sub, reg, W, H):
    s, ox, oy = reg
    return DA.reduce_affine_premult(sub, 1 / s, (-ox / s, -oy / s), W, H, K)


def register(sub, reg, old, ok, W, H):
    """Scale and shift against the fitted picture itself (two rounds), props do not vote."""
    g0 = ndi.gaussian_filter(F.lum(over(old)), 1.2).astype(np.float32); cc = 0
    for _ in range(3):
        new = reduce(sub, reg, W, H); g1 = ndi.gaussian_filter(F.lum(over(new)), 1.2).astype(np.float32)
        M = np.eye(2, 3, dtype=np.float32)
        cc, M = cv2.findTransformECC(g0, g1, M, cv2.MOTION_AFFINE, (3, 200, 1e-6), ok.astype(np.uint8) * 255, 5)
        s, ox, oy = reg; z = (M[0, 0] + M[1, 1]) / 2
        # texel (x,y) of old = z*(x,y)+t in new
        reg = (s * z, ox + M[0, 2] * s / K, oy + M[1, 2] * s / K)
        if abs(z - 1) < 2e-5 and np.abs(M[:, 2]).max() < .02: break
    return reg, float(cc)


def differ(a, b, r=2, sig=1.3):
    """Difference that a shift of up to r texels cannot explain."""
    a = ndi.gaussian_filter(a, (sig, sig, 0)); b = ndi.gaussian_filter(b, (sig, sig, 0)); best = np.full(a.shape[:2], 1e9, np.float32)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            best = np.minimum(best, np.abs(a - np.roll(b, (dy, dx), (0, 1))).mean(-1))
    return best


def chroma(x):
    return np.stack([x[..., 0] - x[..., 1], x[..., 2] - x[..., 1], x[..., 0] - x[..., 2]], -1)


def drop_small(m, n):
    l, _ = ndi.label(m); z = np.bincount(l.ravel()); z[0] = 0
    return (z >= n)[l]


def prop_mask(old, acc, new, spr, opt):
    """spr: the sprite's silhouette at 4x."""
    oa, na = old[..., 3] > 100, new[..., 3] > 100
    d = differ(over(old), over(new)); c = differ(chroma(over(old)), chroma(over(new)))   # colour tells brown wood from grey slate where brightness does not
    quiet = spr & oa & ~ndi.binary_dilation(acc > 12, iterations=20); ys = np.nonzero(spr.any(1))[0]; quiet[int(ys[0] + (ys[-1] - ys[0]) * .5):] = False
    n99, n999 = np.percentile(d[quiet], [99, 99.9]); cn = np.percentile(c[quiet], 99.9)      # how much Gemini redrew what it should have left alone
    hi, lo, ch = min(30., max(14., 2 * n999)), min(8., max(5., n99)), min(28., max(3.2, 1.3 * cn))  # cap outliers from thin/collapsed roof edges
    near = ndi.binary_dilation(spr, iterations=6)
    paint = ndi.binary_dilation(acc > 12, iterations=2)
    gone = drop_small(ndi.binary_opening(oa & ~na, iterations=1), 12) | drop_small(oa & ~na & ~near, 4)
    strong = drop_small(ndi.binary_opening(d > hi, iterations=2), 90) | drop_small(ndi.binary_opening(c > ch, iterations=1), 60)
    back = drop_small(na & ~oa & near, 30)                       # parts of the sprite that the props' picture had lost
    seed = paint | gone | strong | back
    # shadows and rims of the props: weaker difference joined to a seed, not further than 26 texels from it
    weak = ((d > lo) | (c > .6 * ch)) & ndi.binary_dilation(seed, iterations=26)
    l, _ = ndi.label(weak | seed); hit = np.unique(l[seed]); m = np.isin(l, hit[hit > 0])
    m = drop_small(ndi.binary_opening(m, iterations=1), 60) | seed
    # dark props before dark glass hardly differ: a gap between two prop parts belongs to them (disc, so no squares at the seam)
    disc = np.hypot(*np.mgrid[-11:12, -11:12]) <= 11
    m |= ndi.binary_closing(np.pad(m & ~paint | strong, 24), disc)[24:-24, 24:-24]
    hole = ndi.binary_fill_holes(m) & ~m; m |= hole & ~drop_small(hole, 900)
    # torn upper rims of sheets and planks: fine difference right beside the mask
    fine = (differ(over(old), over(new), 0, .8) > max(10, 1.5 * n999)) & ndi.binary_dilation(m, iterations=18)
    l, _ = ndi.label(fine | m); hit = np.unique(l[m]); m = np.isin(l, hit[hit > 0])
    m = ndi.binary_dilation(ndi.binary_closing(np.pad(m, 8), iterations=3)[8:-8, 8:-8] | m, iterations=3)
    H, W = m.shape
    for x0, y0, x1, y1 in opt.get('keep', []): m[y0:y1, x0:x1] = False
    for x0, y0, x1, y1 in opt.get('take', []): m[y0:y1, x0:x1] = True
    # nothing invented: where neither the sprite nor the old picture had anything, nothing comes in
    return m, d, near, (hi, lo, ch)


def membrane(diff, known, fill):
    """Smooth continuation of diff (known pixels) into fill: coarse to fine normalised blur, then relaxation."""
    out = np.zeros_like(diff); w = known.astype(np.float32); got = np.zeros(w.shape, bool)
    for s in (4, 8, 16, 32, 64):
        k = ndi.gaussian_filter(w, s); v = np.stack([ndi.gaussian_filter(diff[..., i] * w, s) for i in range(3)], -1) / np.maximum(k, 1e-6)[..., None]
        n = fill & ~got & (k > .02); out[n] = v[n]; got |= n
    out[known] = diff[known]
    for s in (6, 4, 3, 2, 1.5):
        for _ in range(12):
            b = np.stack([ndi.gaussian_filter(out[..., i] * (known | fill), s) for i in range(3)], -1) / np.maximum(ndi.gaussian_filter((known | fill).astype(np.float32), s), 1e-3)[..., None]
            out[fill] = b[fill]
    return out


def left_over(old, acc, new):
    """House-colour plates and banners that stand unchanged in the new picture: Gemini took them for doors. The thin roof band may stay."""
    l, n = ndi.label(ndi.binary_closing(acc > 100, iterations=1)); out = np.zeros(l.shape, bool); d = differ(over(old), over(new), 1)
    for i in range(1, n + 1):
        q = l == i; core = ndi.binary_erosion(q, iterations=2)
        if q.sum() > 150 and ndi.distance_transform_edt(q).max() > 8 and np.median(d[core]) < 6: out |= q
    return out


def run(key, att='1'):
    d = os.path.join(P.OUT, 'fitted', key); f = json.load(open(d + '/fit.json')); box = f['box']; opt = OPT.get(key, {})
    old = np.asarray(Image.open(d + '/master4x.png').convert('RGBA')); acc = np.asarray(Image.open(d + '/accent4x.png').convert('L'))
    raw = os.path.join(P.OUT, 'raw', 'c_%s_a%s.jpg' % (key, att)); sub, reg, W, H = load_new(key, raw, box)
    o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), box, 0)
    spr = (o[..., 3] > 0).repeat(K, 0).repeat(K, 1)
    ok = ndi.binary_dilation(spr, iterations=6) & ~ndi.binary_dilation(acc > 12, iterations=8)
    ys = np.nonzero(spr.any(1))[0]; ok[int(ys[0] + (ys[-1] - ys[0]) * .65):] = False
    r0 = reg; reg, cc = register(sub, reg, old, ok, W, H); new = reduce(sub, reg, W, H)
    m, dif, near, lim = prop_mask(old, acc, new, spr, opt)
    both_solid = (old[..., 3] > 200) & (new[..., 3] > 200)
    na = new[..., 3].astype(np.float32) * (near | both_solid)     # keep solid building shared by old & new even past collapsed sprite rim
    both = (old[..., 3] > 240) & (new[..., 3] > 240)
    ring = ndi.binary_dilation(m, iterations=14) & ~m & both & (dif < 14)
    dt = old[..., :3].astype(np.float32) - new[..., :3]
    dt = np.stack([ndi.gaussian_filter(dt[..., i] * ring, 2.5) for i in range(3)], -1) / np.maximum(ndi.gaussian_filter(ring.astype(np.float32), 2.5), 1e-3)[..., None]
    t = membrane(np.clip(dt, -28, 28), ring, m)
    far = np.clip(1 - ndi.distance_transform_edt(m) / 90, .45, 1)[..., None]     # deep inside a large hole the new picture's own tone counts more
    col = np.clip(new[..., :3] + t * far, 0, 255)
    w = np.clip(ndi.distance_transform_edt(m) / 2.5, 0, 1)                # seam: blended inside the mask only, over two texels
    w = np.where((old[..., 3] > 200) & (na > 200) & ~(acc > 8), w, 1.)[..., None]
    ra = old[..., 3:] * (1 - w) + na[..., None] * w; rc = old[..., :3] * (1 - w) + col * w
    res = old.copy(); out = np.dstack([rc, ra]); res[m] = np.clip(np.round(out[m]), 0, 255).astype(np.uint8)
    lone = (res[..., 3] > 0) & ~drop_small(ndi.binary_dilation(res[..., 3] > 60, iterations=2), 60) & m; res[lone, 3] = 0
    # crumbs (3801c): a sliver of the new picture that sticks out of the outline and is under 7 texels wide (CITY22: pale eaves tip x182-188 y268-274) is cut;
    # an opening, not a clamp to the sprite silhouette, so that the smooth outline of the picture stays smooth
    disc = np.hypot(*np.mgrid[-3:4, -3:4]) <= 3.2
    solid = ndi.binary_opening(np.pad(res[..., 3] > 80, 8), disc)[8:-8, 8:-8]
    out_ = m & (res[..., 3] > 0) & ~ndi.binary_dilation(solid, iterations=1) & ~ndi.binary_dilation(spr, iterations=1); res[out_, 3] = 0
    for x0, y0, x1, y1 in opt.get('cut', []): res[y0:y1, x0:x1][..., 3][m[y0:y1, x0:x1] & ~solid[y0:y1, x0:x1]] = 0
    res[res[..., 3] == 0] = 0
    e = os.path.join(P.OUT, 'clean', key); os.makedirs(e, exist_ok=True)
    Image.fromarray(res).save(e + '/master4x.png'); Image.fromarray((m * 255).astype(np.uint8)).save(e + '/mask.png')
    keep = ~m & (old[..., 3] > 0); lost = drop_small(ndi.binary_erosion(spr, iterations=5) & (res[..., 3] < 60), 30)
    json.dump(dict(f, clean=dict(source=os.path.basename(raw), reg=[float(v) for v in reg], match=cc, garrisoned_from=f.get('source'))), open(e + '/fit.json', 'w'))
    print('%s match %.4f scale x%.4f shift %.2f,%.2f texel | building taken new %.0f%% | tone %.1f (max %.1f) | changed outside mask %d | sprite area empty %d | limits %.1f %.1f %.1f' % (
        key, cc, reg[0] / r0[0], (reg[1] - r0[1]) / reg[0] * K, (reg[2] - r0[2]) / reg[0] * K, 100 * (m & spr).sum() / spr.sum(), np.abs(t[m & (na > 200)]).mean(), np.abs(t[m]).max(),
        int((res[keep] != old[keep]).any(-1).sum()), int(lost.sum()), *lim))
    lo_ = left_over(old, acc, new)
    if lo_.any(): print('   NOT REMOVED: plates or banner still there, %d texels: clean_prep.py --again %s:%s, draw again' % (lo_.sum(), key, att))
    pink = (np.minimum(res[..., 0], res[..., 2]).astype(int) - res[..., 1] > 24) & m & (res[..., 3] > 60)
    if pink.sum() > 20: print('   MAGENTA left: %d texels' % pink.sum())
    bg = np.array([70, 84, 52.]); v = lambda x: (x[..., :3] * (x[..., 3:] / 255.) + bg * (1 - x[..., 3:] / 255.)).astype(np.uint8)
    q = v(old).copy(); q[m] = (q[m] * .5 + np.array([255, 0, 255]) * .5).astype(np.uint8)
    Image.fromarray(np.vstack([np.hstack([v(old), q]), np.hstack([v(new), v(res)]), np.hstack([np.clip(dif * 6, 0, 255).astype(np.uint8)[..., None].repeat(3, -1), v(res)])])).save(os.path.join(P.OUT, 'trial', 'clean_%s.png' % key))


if __name__ == '__main__':
    for a in sys.argv[1:]: run(*a.split(':'))
