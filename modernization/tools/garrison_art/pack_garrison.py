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
    """The side's layout in true physical cloth space (w x h) so angled isometric walls foreshorten cleanly."""
    if side not in _EMB:
        _EMB[side] = emblem(side)
    W, H = max(16, int(round(w * Q))), max(16, int(round(h * Q)))
    t = Image.new('L', (W, H)); d = ImageDraw.Draw(t); tall = h > w * 1.18
    if side == 'GDI':
        mn = min(W, H)
        g = max(2.1 * Q, mn * (0.092 if tall else 0.088))
        b = max(1.15 * Q, mn * (0.038 if tall else 0.042))
        d.rectangle((g, g, W - g, H - g), outline=255, width=max(1, int(round(b))))
        ew = min(W * (0.72 if tall else 0.56), W - 2 * (g + b + 1.0 * Q))
    else:
        u = H * (0.028 if tall else 0.036)
        for a, b in ((1.8, 2.85), (3.4, 3.95)) if tall else ((1.5, 2.75), (3.4, 4.05)):
            d.rectangle((0, a * u, W, b * u), fill=255); d.rectangle((0, H - b * u, W, H - a * u), fill=255)
        ew = W * (0.76 if tall else 0.52)
    e = _EMB[side]; eh = ew * e.height / e.width; cap = H * (0.65 if side == 'GDI' else 0.56)
    if eh > cap:
        ew *= cap / eh; eh = cap
    e = e.resize((max(1, int(round(ew))), max(1, int(round(eh)))), Image.LANCZOS)
    g_im = Image.new('L', (W, H)); g_im.paste(e, ((W - e.width) // 2, (H - e.height) // 2))
    t = ImageChops.lighter(t, g_im)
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


def _robust_poly(xs, ys, deg=2, iters=5):
    xs = np.asarray(xs, np.float64); ys = np.asarray(ys, np.float64)
    if len(xs) <= deg + 1:
        deg = max(0, len(xs) - 1)
    xm = xs.mean(); xr = max(1.0, (xs.max() - xs.min()) / 2.0); xn = (xs - xm) / xr
    w = np.ones_like(xs); p = np.zeros(deg + 1)
    for _ in range(iters):
        p = np.polyfit(xn, ys, deg, w=np.sqrt(w))
        res = np.abs(ys - np.polyval(p, xn))
        mad = max(0.6, float(np.median(res)) * 1.4826)
        w = np.where(res <= 1.8 * mad, 1.0, (1.8 * mad / np.maximum(res, 1e-6)) ** 2)
    return p, xm, xr


def _eval_poly(fit, x):
    p, xm, xr = fit
    return np.polyval(p, (np.asarray(x, np.float64) - xm) / xr)


def fit_cloth_frame(cloth):
    """4-edge Coons cloth boundary in slope-rectified space + physical 3D isometric banner dimensions."""
    mask = cloth['mask']; H0, W0 = mask.shape
    x0, x1 = cloth['x0'], cloth['x1']
    xs_all = np.arange(x0, x1 + 1, dtype=np.float64)
    good = np.nonzero(cloth['ok'])[0]
    use = good[1:-1] if len(good) > 10 else good

    xs_u = xs_all[use]
    t_raw = cloth['top'][use].astype(np.float64); b_raw = cloth['bot'][use].astype(np.float64)
    pt1, _, xr1 = _robust_poly(xs_u, t_raw, deg=1); pb1, _, _ = _robust_poly(xs_u, b_raw, deg=1)
    m = 0.65 * (pt1[0] / xr1) + 0.35 * (pb1[0] / xr1)
    if abs(m) < 0.06:
        m = 0.0
    m = float(np.clip(m, -0.62, 0.62)); xc = 0.5 * (x0 + x1)

    t_rect = t_raw - m * (xs_u - xc); b_rect = b_raw - m * (xs_u - xc)
    med_t = ndi.median_filter(t_rect, size=min(9, max(3, len(t_rect) | 1)))
    keep_t = (t_rect - med_t) < 2.2
    if keep_t.sum() < max(6, len(t_rect) // 2):
        keep_t = np.ones_like(t_rect, bool)
    deg_tb = 2 if len(xs_u) >= 16 else 1
    fit_T = _robust_poly(xs_u[keep_t], t_rect[keep_t], deg=deg_tb)
    fit_B = _robust_poly(xs_u, b_rect, deg=deg_tb)

    xc_arr = np.arange(W0, dtype=np.float64).clip(x0, x1)
    T_col = _eval_poly(fit_T, xc_arr); B_col = _eval_poly(fit_B, xc_arr)

    ys_m, xs_m = np.nonzero(mask)
    y_rect_m = ys_m - m * (xs_m - xc)
    v_m = (y_rect_m - T_col[xs_m]) / np.maximum(B_col[xs_m] - T_col[xs_m], 4.0)

    nbins = max(8, min(32, int(np.median(B_col[x0:x1 + 1] - T_col[x0:x1 + 1]) // 2)))
    vs_s, ls_s, rs_s = [], [], []
    edges = np.linspace(0.06, 0.94, nbins + 1)
    for bi in range(nbins):
        sel = (v_m >= edges[bi]) & (v_m < edges[bi + 1])
        if sel.sum() >= 4:
            xvals = xs_m[sel]
            vs_s.append(0.5 * (edges[bi] + edges[bi + 1])); ls_s.append(float(xvals.min())); rs_s.append(float(xvals.max()))
    if len(vs_s) >= 6:
        deg_lr = 2 if (len(vs_s) >= 10 and (B_col[x0:x1 + 1] - T_col[x0:x1 + 1]).mean() >= 28) else 1
        fit_L = _robust_poly(vs_s, ls_s, deg=deg_lr); fit_R = _robust_poly(vs_s, rs_s, deg=deg_lr)
    else:
        fit_L = (np.array([float(x0)]), 0.5, 1.0); fit_R = (np.array([float(x1)]), 0.5, 1.0)

    v_probe = np.linspace(0.15, 0.85, 15)
    w_screen = float(np.mean(_eval_poly(fit_R, v_probe) - _eval_poly(fit_L, v_probe)))
    h_screen = float(np.mean(B_col[x0:x1 + 1] - T_col[x0:x1 + 1]))
    W_phys = max(8.0, w_screen * np.sqrt(1.0 + 4.0 * m * m))
    H_phys = max(8.0, h_screen / 0.8660254)
    return dict(m=m, xc=xc, x0=x0, x1=x1, fit_T=fit_T, fit_B=fit_B, fit_L=fit_L, fit_R=fit_R,
                w_screen=w_screen, h_screen=h_screen, W_phys=W_phys, H_phys=H_phys)


def anchor_damaged_frame(part0, cloth1, j1):
    """Anchor a torn damaged banner onto its intact frame's 4-edge cloth mesh so torn flags rip cleanly instead of shrinking."""
    if part0 is None or part0[4] is None:
        return None
    _, _, j0, _, cloth0, _ = part0
    fr0 = fit_cloth_frame(cloth0)
    dx_box = (j0['box'][0] - j1['box'][0]) * 4.0
    dy_box = (j0['box'][1] - j1['box'][1]) * 4.0
    m0, m1 = cloth0['mask'], cloth1['mask']
    H1, W1 = m1.shape
    y0s, x0s = np.nonzero(m0); y1s, _ = np.nonzero(m1)
    x0_sh = x0s + int(round(dx_box)); y0_sh = y0s + int(round(dy_box))

    def overlap_at(sx, sy):
        xx, yy = x0_sh + sx, y0_sh + sy
        inb = (xx >= 0) & (xx < W1) & (yy >= 0) & (yy < H1)
        return int(m1[yy[inb], xx[inb]].sum()) if inb.any() else 0

    ov0 = overlap_at(0, 0) / max(1, int(m1.sum()))
    if ov0 >= 0.65:
        sx, sy = 0, 0
    else:
        # Collapsed wall drop: prefer top-rod alignment on overlap ties so torn top scraps stay anchored to the rod
        y_top_drop = float(y1s.min() - (y0s.min() + dy_box))
        best = (-1, -1e9, 0, 0)
        for sy_c in range(-8, 65, 2):
            for sx_c in range(-12, 13, 2):
                ov = overlap_at(sx_c, sy_c)
                key_score = (ov, -abs(sy_c - y_top_drop) - 0.5 * abs(sx_c))
                if key_score > best[:2]:
                    best = (ov, key_score[1], sx_c, sy_c)
        if best[0] / max(1, int(m1.sum())) < 0.35:
            return None
        b2 = best
        for sy_c in range(best[3] - 2, best[3] + 3):
            for sx_c in range(best[2] - 2, best[2] + 3):
                ov = overlap_at(sx_c, sy_c)
                key_score = (ov, -abs(sy_c - y_top_drop) - 0.5 * abs(sx_c))
                if key_score > b2[:2]:
                    b2 = (ov, key_score[1], sx_c, sy_c)
        sx, sy = b2[2], b2[3]

    tx, ty = dx_box + sx, dy_box + sy

    def shift_x(fit, sx_, sy_):
        p, xm, xr = fit; p2 = p.copy(); p2[-1] += sy_; return (p2, xm + sx_, xr)

    def shift_v(fit, sx_):
        p, vm, vr = fit; p2 = p.copy(); p2[-1] += sx_; return (p2, vm, vr)

    return dict(m=fr0['m'], xc=fr0['xc'] + tx, x0=fr0['x0'] + tx, x1=fr0['x1'] + tx,
                fit_T=shift_x(fr0['fit_T'], tx, ty), fit_B=shift_x(fr0['fit_B'], tx, ty),
                fit_L=shift_v(fr0['fit_L'], tx), fit_R=shift_v(fr0['fit_R'], tx),
                w_screen=fr0['w_screen'], h_screen=fr0['h_screen'],
                W_phys=fr0['W_phys'], H_phys=fr0['H_phys'])


def _cloth_folds(luma, mask):
    """Smooth 3D fold height Z & crease shading dL via regularized Fourier shape-from-shading + sharp fabric grain."""
    H0, W0 = luma.shape
    ys, xs = np.nonzero(mask)
    if len(xs) < 20:
        z = np.zeros_like(luma, np.float32); return z, z, 160.0, z, 0.0
    pad = 16
    y0, y1 = max(0, ys.min() - pad), min(H0, ys.max() + pad + 1)
    x0, x1 = max(0, xs.min() - pad), min(W0, xs.max() + pad + 1)
    sub_m = mask[y0:y1, x0:x1]; sub_l = luma[y0:y1, x0:x1].astype(np.float32)
    core = ndi.binary_erosion(sub_m, iterations=2)
    if core.sum() < 25:
        core = sub_m
    med_l = max(40.0, float(np.median(sub_l[core])))
    _, idx = ndi.distance_transform_edt(~core, return_indices=True)
    filled = sub_l[idx[0], idx[1]]

    # Sharp cloth micro-grain for shading; smooth fold scale (sigma=2.1) for fluid non-jagged UV warp
    grain_sub = (filled - ndi.gaussian_filter(filled, 1.2)) / med_l
    Ls = ndi.gaussian_filter(filled, 2.1)
    cy, cx = np.nonzero(core)
    A = np.column_stack([cx, cy, np.ones_like(cx)])
    coef, _, _, _ = np.linalg.lstsq(A, Ls[cy, cx], rcond=None)
    gy, gx = np.mgrid[0:Ls.shape[0], 0:Ls.shape[1]]
    dL_raw = (Ls - (coef[0] * gx + coef[1] * gy + coef[2])) / med_l
    fold_std = float(np.std(dL_raw[core]))
    win = ndi.gaussian_filter(sub_m.astype(np.float32), 1.8)
    dL_sub = dL_raw * win

    ph, pw = dL_sub.shape; pf = 16
    f_in = np.pad(dL_sub, pf, mode='reflect'); Fh, Fw = f_in.shape
    wy = 2 * np.pi * np.fft.fftfreq(Fh)[:, None]; wx = 2 * np.pi * np.fft.rfftfreq(Fw)[None, :]
    lx, ly = 0.7071, 0.7071
    proj = lx * wx + ly * wy; perp = -ly * wx + lx * wy; w2 = wx * wx + wy * wy
    denom = proj * proj + 0.18 * perp * perp + 0.008 + 0.035 * (w2 ** 2)
    Z_hat = (-1j * proj / denom) * np.fft.rfft2(f_in); Z_hat[0, 0] = 0
    Z_sub = np.fft.irfft2(Z_hat, s=(Fh, Fw)).astype(np.float32)[pf:pf + ph, pf:pf + pw]
    Z_sub = ndi.gaussian_filter(Z_sub - float(np.mean(Z_sub[core])), 1.0)
    Z_norm = np.clip(Z_sub / max(0.35, float(np.std(Z_sub[core]))), -3.2, 3.2)
    dL_norm = np.clip(ndi.gaussian_filter(dL_raw, 1.8) / max(0.08, fold_std), -3.0, 3.0) * win

    Z_full = np.zeros_like(luma, np.float32); dL_full = np.zeros_like(luma, np.float32); g_full = np.zeros_like(luma, np.float32)
    Z_full[y0:y1, x0:x1] = Z_norm; dL_full[y0:y1, x0:x1] = dL_norm; g_full[y0:y1, x0:x1] = grain_sub
    return Z_full, dL_full, med_l, g_full, fold_std


def mark(cloth, side, acc, luma, frame_override=None, damaged=False):
    """Map the faction design onto the 3D draped cloth: 4-edge Coons patch, isometric aspect, fold warp, dyed-fabric shading.
    Returns dict {ink: (cover, rgb)} for 'black' and 'white' inks at 4x on the drawing's canvas.
    """
    H0, W0 = acc.shape
    fr = frame_override if frame_override is not None else fit_cloth_frame(cloth)
    m, xc = fr['m'], fr['xc']
    tex = texture(side, fr['W_phys'], fr['H_phys']); th, tw = tex.shape
    Z, dL, med_l, grain, fold_std = _cloth_folds(luma, cloth['mask'])

    ys_m, xs_m = np.nonzero(cloth['mask'])
    x_min, x_max = max(0, int(xs_m.min()) - 4), min(W0 - 1, int(xs_m.max()) + 4)
    y_min, y_max = max(0, int(ys_m.min()) - 4), min(H0 - 1, int(ys_m.max()) + 4)
    bw, bh = x_max - x_min + 1, y_max - y_min + 1

    S = 4
    yy_s, xx_s = np.mgrid[y_min * S:(y_max + 1) * S, x_min * S:(x_max + 1) * S]
    yy = (yy_s + 0.5) / S; xx = (xx_s + 0.5) / S

    y_rect = yy - m * (xx - xc)
    x_cl = np.clip(xx, fr['x0'], fr['x1'])
    T_xy = _eval_poly(fr['fit_T'], x_cl); B_xy = _eval_poly(fr['fit_B'], x_cl)
    H_xy = np.maximum(B_xy - T_xy, 4.0); v0 = (y_rect - T_xy) / H_xy
    v_cl = np.clip(v0, 0.0, 1.0)
    L_xy = _eval_poly(fr['fit_L'], v_cl); R_xy = _eval_poly(fr['fit_R'], v_cl)
    W_xy = np.maximum(R_xy - L_xy, 4.0); u0 = (xx - L_xy) / W_xy

    Z_s = ndi.map_coordinates(Z, [yy, xx], order=1, mode='nearest')
    dL_s = ndi.map_coordinates(dL, [yy, xx], order=1, mode='nearest')
    dLy, dLx = np.gradient(dL)
    dLx_s = ndi.map_coordinates(dLx, [yy, xx], order=1, mode='nearest')
    dLy_s = ndi.map_coordinates(dLy, [yy, xx], order=1, mode='nearest')

    depth = float(np.clip((fold_std - 0.025) / 0.11, 0.25, 1.35))
    sz_scale = float(np.clip(min(fr['w_screen'], fr['h_screen']) / 38.0, 0.65, 1.65))
    amp = depth * sz_scale
    pin = np.clip(0.20 + 0.80 * np.clip(v0 * 2.2, 0.0, 1.0), 0.20, 1.0)
    disp_x_px = amp * pin * (1.20 * dL_s + 0.65 * dLx_s - 0.65 * m * Z_s)
    disp_y_px = amp * pin * (1.70 * Z_s - 1.30 * dL_s + 0.50 * dLy_s)

    u = u0 + disp_x_px / W_xy; v = v0 + disp_y_px / H_xy
    big = ndi.map_coordinates(ndi.gaussian_filter(tex, Q / S * 0.52), [v * th, u * tw], order=1, cval=0.0)
    a = np.zeros((H0, W0), np.float32)
    a[y_min:y_max + 1, x_min:x_max + 1] = big.reshape(bh, S, bw, S).mean((1, 3))

    inside = ndi.gaussian_filter(ndi.binary_dilation(cloth['mask'], iterations=2).astype(np.float32), 0.65)
    acc_tight = np.clip((acc - 0.14) / 0.86, 0.0, 1.0)
    a *= acc_tight * inside

    r = luma / med_l
    yy0, xx0 = np.mgrid[0:H0, 0:W0]
    weave = 0.5 * (np.sin(xx0 * 2.1 + yy0 * 0.3) * np.sin(yy0 * 2.1 - xx0 * 0.3))
    fabric_mod = np.clip(1.0 + 0.28 * grain + 0.035 * weave, 0.84, 1.08)
    if damaged:
        dist_edge = ndi.distance_transform_edt(cloth['mask'])
        char_fade = np.where((dist_edge < 4.5) & (r < 0.70), np.clip(0.42 + 0.13 * dist_edge, 0.42, 1.0), 1.0)
    else:
        char_fade = 1.0

    alpha_b = np.clip(a * 0.85 * fabric_mod * char_fade * (1.0 - 0.10 * np.clip(r - 1.00, 0.0, 1.0) + 0.08 * np.clip(0.84 - r, 0.0, 1.0)), 0.0, 0.93)
    shade_b = np.clip(r ** 1.65, 0.10, 1.75)
    crest_b = np.clip((r - 1.02) * 44.0, 0.0, 18.0)
    rgb_b = np.clip(np.stack([19.0 * shade_b + crest_b * 1.02, 18.0 * shade_b + crest_b, 17.0 * shade_b + crest_b * 0.95], -1), 0, 255)

    alpha_w = np.clip(a * 0.87 * fabric_mod * char_fade, 0.0, 0.94)
    shade_w = np.clip(r ** 1.25, 0.22, 1.12)
    rgb_w = np.clip(np.stack([236.0 * shade_w, 233.0 * shade_w, 224.0 * shade_w], -1), 0, 255)
    return {'black': (alpha_b, rgb_b), 'white': (alpha_w, rgb_w)}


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
        fr_ov = anchor_damaged_frame(parts[0], cloth, j) if state == 1 else None
        for s, side in enumerate(SIDES):
            inks_out = mark(cloth, side, acc, luma, frame_override=fr_ov, damaged=(state == 1))
            for i, ink in enumerate(INKS):
                cover, rgbi = inks_out[ink]
                cover = cover * m[..., 3] / 255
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
    cache0 = {}
    for key in keys:
        m, acc, j, luma, cloth, cand = analyse(key); g = AC.THEATER[j['th']]['ground']; row = []
        if key.endswith('0'):
            cache0[key] = (m, acc, j, luma, cloth, cand)
        if cloth is None:
            continue
        damaged = key.endswith('1')
        p0 = cache0.get(key[:-1] + '0')
        if damaged and p0 is None and os.path.isdir(os.path.join(FITTED, key[:-1] + '0')):
            p0 = analyse(key[:-1] + '0'); cache0[key[:-1] + '0'] = p0
        fr_ov = anchor_damaged_frame(p0, cloth, j) if damaged else None
        ys, xs = np.nonzero(cloth['mask']); p = 14
        box = (max(0, xs.min() - p), max(0, ys.min() - p), min(acc.shape[1], xs.max() + p), min(acc.shape[0], ys.max() + p))
        for side, col in (('GDI', R.GOLD), ('NOD', R.RED)):
            img, _ = R.paint(key, col); cover, rgbi = mark(cloth, side, acc, luma, frame_override=fr_ov, damaged=damaged)['black']
            o = img.astype(np.float32); a = cover[..., None]
            o[..., :3] = o[..., :3] * (1 - a) + rgbi * a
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
