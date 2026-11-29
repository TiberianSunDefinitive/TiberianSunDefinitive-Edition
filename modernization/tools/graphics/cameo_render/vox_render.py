"""vox_render -- supersampled offline voxel cameo renderer (own code, reads .vxl/.hva through voxeldemo's voxcore).

Not the engine's splat path: every exposed, camera-facing voxel face is sampled on a fine grid (<= 0.8 supersampled
pixel spacing) and z-buffered into a G-buffer at SS x the final size; lighting happens per pixel from the G-buffer,
then the result is box-downsampled to the final size.

Two shading modes (the point of the demo):
  mode='plain'   hard cube faces, flat per-face normal, no AO, no smoothing   (what a voxel model really is)
  mode='smooth'  stored per-voxel normals, depth-aware bilateral smoothing of normal/colour/AO, rounded silhouette,
                 voxel AO + screen-space AO, soft specular                    (the mitigation)
Both: key/fill/rim lights in linear light, soft ground shadow, house colour via voxcore.house_palette.
"""
import os, sys, math
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
VOXDIR = os.path.normpath(os.path.join(HERE, '..', '..', 'voxeldemo'))
sys.path.insert(0, VOXDIR)
import voxcore as vc            # noqa: E402

GFX = vc.GFX


# ------------------------------------------------------------------ small image helpers
def gauss_kernel(sigma, radius=None):
    radius = radius or max(1, int(math.ceil(sigma * 3)))
    x = np.arange(-radius, radius + 1, dtype=np.float32)
    k = np.exp(-0.5 * (x / sigma) ** 2); return k / k.sum()


def blur(a, sigma):
    """separable gaussian, edge-clamped. a: (h, w) or (h, w, c)"""
    if sigma <= 0.01:
        return a
    k = gauss_kernel(sigma); r = len(k) // 2
    out = a.astype(np.float32)
    for ax in (0, 1):
        pad = [(0, 0)] * out.ndim; pad[ax] = (r, r)
        p = np.pad(out, pad, mode='edge')
        acc = np.zeros_like(out)
        for i, kv in enumerate(k):
            sl = [slice(None)] * out.ndim; sl[ax] = slice(i, i + out.shape[ax])
            acc += kv * p[tuple(sl)]
        out = acc
    return out


def bilateral(attrs, depth, mask, sigma, ztol):
    """separable depth-aware gaussian over drawn pixels (two passes). attrs (h,w,c). Pixels within the kernel reach of a
    drawn pixel also receive a value (needed for the rounded silhouette). Returns attrs, same shape."""
    k = gauss_kernel(sigma); r = len(k) // 2
    A = attrs * mask[..., None]; d = np.where(mask, depth, 0).astype(np.float32); m = mask.astype(np.float32)
    for ax in (0, 1):
        pad2 = [(0, 0)] * 2; pad2[ax] = (r, r)
        pA = np.pad(A, pad2 + [(0, 0)], mode='constant'); pm_ = np.pad(m, pad2, mode='constant')
        pd = np.pad(d, pad2, mode='constant')
        accA = np.zeros_like(A); accd = np.zeros_like(d); accw = np.zeros_like(m)
        for i, kv in enumerate(k):
            sl = [slice(None)] * 2; sl[ax] = slice(i, i + A.shape[ax]); sl = tuple(sl)
            mn = pm_[sl]
            wz = np.where(m > 0, np.exp(-((pd[sl] - d) / ztol) ** 2), 1.0)
            w_ = kv * mn * wz
            accA += w_[..., None] * pA[sl]; accd += w_ * pd[sl]; accw += w_
        ok = accw > 1e-4
        A = np.where(ok[..., None], accA / np.maximum(accw, 1e-6)[..., None], 0)
        d = np.where(ok, accd / np.maximum(accw, 1e-6), 0).astype(np.float32); m = ok.astype(np.float32)
    return A


def srgb2lin(c):
    c = np.asarray(c, np.float32) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin2srgb(c):
    c = np.clip(c, 0, 1)
    return (np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055) * 255.0).astype(np.float32)


# ------------------------------------------------------------------ scene description
class Part:
    """one voxel model instance: model name, 3x3 rotation about z (heading handled globally), local offset"""
    def __init__(self, name, offset=(0, 0, 0), yaw=0.0, frame=0, skip_layers=()):
        self.name, self.offset, self.yaw, self.frame, self.skip_layers = name, offset, yaw, frame, skip_layers


_MODELS = {}


# files whose names the MIX name resolver could not recover: alias -> (vxl path, hva path), filled by the caller
ALIASES = {}


def get_model(name):
    if name not in _MODELS:
        if name in ALIASES:
            v, h = ALIASES[name]
            _MODELS[name] = vc.Model(name, vxl=v, hva=h)
        else:
            _MODELS[name] = vc.Model(name)
    return _MODELS[name]


def rz(th):
    c, s = math.cos(th), math.sin(th)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], np.float64)


def collect(parts, heading_deg, palette):
    """returns dict of per-voxel arrays in the heading-rotated 'camera world' (x right, y away, z up)."""
    H = rz(math.radians(heading_deg))
    out = dict(pos=[], nrm=[], col=[], ao=[], axes=[], dims=[], sid=[], vox=[], occ=[])
    tabs = vc.normal_tables()
    for part in parts:
        model = get_model(part.name)
        Rp = H @ rz(part.yaw)
        off = H @ np.array(part.offset, np.float64)
        for layer in range(model.layer_count):
            if layer in part.skip_layers:
                continue
            sec = model.section(layer)
            lm = model.layer_matrix(layer, part.frame).r.astype(np.float64)
            R = Rp @ lm[:, :3]; T = Rp @ lm[:, 3] + off
            size = np.array([sec.xs, sec.ys, sec.zs], np.float64)
            vs = (sec.maxb.astype(np.float64) - sec.minb.astype(np.float64)) / size    # voxel size, section units
            idx = np.stack([sec.vx, sec.vy, sec.vz], 1)
            ps = sec.minb.astype(np.float64) + (idx + 0.5) * vs
            pos = ps @ R.T + T
            tab = tabs.get(sec.ntype)
            if tab is not None:
                n = tab[np.minimum(sec.vn, len(tab) - 1)].astype(np.float64)
                n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6)
                nw = n @ R.T
                nw /= np.maximum(np.linalg.norm(nw, axis=1, keepdims=True), 1e-6)
            else:
                nw = np.tile([0, 0, 1.0], (len(idx), 1))
            # occupancy for face exposure
            occ = np.zeros((sec.xs + 2, sec.ys + 2, sec.zs + 2), bool)
            occ[idx[:, 0] + 1, idx[:, 1] + 1, idx[:, 2] + 1] = True
            out['pos'].append(pos); out['nrm'].append(nw); out['col'].append(sec.vc.astype(np.int64))
            out['ao'].append(vc.section_ao(sec).astype(np.float64))
            out['axes'].append(np.tile((R * vs[None, :]).reshape(1, 9), (len(idx), 1)))   # columns = voxel edge vectors
            out['dims'].append(np.tile(vs, (len(idx), 1)))
            out['sid'].append(np.full(len(idx), len(out['sid'])))
            out['occ'].append((occ, idx, R, vs))
    for k in ('pos', 'nrm', 'col', 'ao', 'axes', 'dims', 'sid'):
        out[k] = np.concatenate(out[k])
    return out


# ------------------------------------------------------------------ rasteriser
def render(parts, side='GDI', heading=225.0, elev_deg=38.0, mode='smooth', size=(256, 192), ss=4,
           fit_w=0.82, fit_h=0.62, center=(0.5, 0.60), backdrop=None, horizon=None, hover=0.0,
           light=(-0.55, -0.40, 0.73), ground_shadow=True, voxel_scale_hint=None, quiet=True, lights=None, house_hsv=None, pal_fn=None, overlay=None, black_lift=0.0):
    W, Hh = size
    pal = vc.house_palette(vc.load_palette('UNITTEM.PAL'), house_hsv or vc.HOUSES[side])
    if pal_fn is not None:
        pal = pal_fn(pal.copy())
    D = collect(parts, heading, pal)
    pos = D['pos']; n_vox = len(pos)
    e = math.radians(elev_deg); se, ce = math.sin(e), math.cos(e)
    # screen: sx = x, su = y*se + z*ce (up), w = z*se - y*ce (toward viewer)
    sx = pos[:, 0]; su = pos[:, 1] * se + pos[:, 2] * ce; wv = pos[:, 2] * se - pos[:, 1] * ce
    vmean = float(np.mean(D['dims']))
    pad = vmean * 0.9
    bx0, bx1 = sx.min() - pad, sx.max() + pad; by0, by1 = su.min() - pad, su.max() + pad
    scale = min(fit_w * W / (bx1 - bx0), fit_h * Hh / (by1 - by0))          # final px per unit
    cxs = (bx0 + bx1) / 2; cys = (by0 + by1) / 2
    S = scale * ss                                                          # SS px per unit
    ox = center[0] * W * ss - cxs * S; oy = center[1] * Hh * ss + cys * S    # screen y down = oy - su*S
    vox_px = vmean * S

    # ---- face table: exposed + camera facing
    toward = np.array([0.0, -ce, se])                                       # unit vector pointing at the camera
    faces = []   # (voxel idx array, axis, sign)
    base = 0
    voxrec = []
    for (occ, idx, R, vs) in D['occ']:
        n = len(idx)
        for ax in range(3):
            for sg in (-1, 1):
                nw = R[:, ax] * sg / max(np.linalg.norm(R[:, ax]), 1e-9)
                if np.dot(nw, toward) <= 0.02:
                    continue
                nb = idx.copy(); nb[:, ax] += sg
                ex = ~occ[nb[:, 0] + 1, nb[:, 1] + 1, nb[:, 2] + 1]
                ii = np.nonzero(ex)[0]
                if len(ii):
                    faces.append((base + ii, ax, sg, nw, R, vs))
        base += n
    nf = sum(len(f[0]) for f in faces)
    if not quiet:
        print('voxels', n_vox, 'faces', nf, 'vox px (ss)', round(vox_px, 1), 'scale', round(scale, 3))
    k = int(max(2, math.ceil(vox_px / 0.8)))
    k = min(k, 40)
    g = (np.arange(k, dtype=np.float64) + 0.5) / k - 0.5
    gu, gv = np.meshgrid(g, g); gu = gu.ravel(); gv = gv.ravel()

    HH, WW = Hh * ss, W * ss
    zbuf = np.full(HH * WW, -1e18, np.float32)
    fid = np.full(HH * WW, -1, np.int64)
    # global face table arrays
    f_vox = np.concatenate([f[0] for f in faces]); f_nrm = np.concatenate([np.tile(f[3], (len(f[0]), 1)) for f in faces])
    f_start = np.cumsum([0] + [len(f[0]) for f in faces])
    for fi, (vi, ax, sg, nw, R, vs) in enumerate(faces):
        a1, a2 = [a for a in range(3) if a != ax]
        c0 = pos[vi] + (R[:, ax] * vs[ax] * 0.5 * sg)[None, :]
        t1 = R[:, a1] * vs[a1]; t2 = R[:, a2] * vs[a2]
        CH = max(1, 2_000_000 // (k * k))
        for s0 in range(0, len(vi), CH):
            s1 = min(len(vi), s0 + CH); m = s1 - s0
            P = c0[s0:s1, None, :] + gu[None, :, None] * t1[None, None, :] + gv[None, :, None] * t2[None, None, :]
            P = P.reshape(-1, 3)
            px = np.floor(ox + P[:, 0] * S).astype(np.int64)
            py = np.floor(oy - (P[:, 1] * se + P[:, 2] * ce) * S).astype(np.int64)
            dp = (P[:, 2] * se - P[:, 1] * ce).astype(np.float32)
            ok = (px >= 0) & (px < WW) & (py >= 0) & (py < HH)
            px, py, dp = px[ok], py[ok], dp[ok]
            ids = np.repeat(np.arange(f_start[fi] + s0, f_start[fi] + s1), k * k)[ok]
            pix = py * WW + px
            o = np.lexsort((dp, pix)); pix, dp, ids = pix[o], dp[o], ids[o]
            last = np.ones(len(pix), bool); last[:-1] = pix[1:] != pix[:-1]
            pix, dp, ids = pix[last], dp[last], ids[last]
            better = dp > zbuf[pix]
            zbuf[pix[better]] = dp[better]; fid[pix[better]] = ids[better]
    mask = fid >= 0
    fidc = np.maximum(fid, 0)
    vox = f_vox[fidc]
    albedo = srgb2lin(pal[D['col'][vox]]).astype(np.float32)               # (n,3)
    if black_lift > 0:
        albedo = albedo + black_lift * (1 - albedo)
    hh = HH
    albedo = albedo.reshape(hh, WW, 3) * mask.reshape(hh, WW, 1)
    mask2 = mask.reshape(hh, WW); depth = zbuf.reshape(hh, WW)
    depth = np.where(mask2, depth, 0).astype(np.float32)
    if mode == 'plain':
        nrm = f_nrm[fidc].reshape(hh, WW, 3).astype(np.float32)
        ao = np.ones((hh, WW), np.float32)
        alpha = mask2.astype(np.float32)
    else:
        nrm = D['nrm'][vox].reshape(hh, WW, 3).astype(np.float32)
        # blend a little of the flat face normal so silhouettes keep their form, then smooth
        nrm = nrm * 0.8 + f_nrm[fidc].reshape(hh, WW, 3).astype(np.float32) * 0.2
        ao = D['ao'][vox].reshape(hh, WW).astype(np.float32)
        sig = max(1.0, 0.45 * vox_px)
        attrs = np.concatenate([nrm, albedo, ao[..., None]], 2)
        sm = bilateral(attrs, depth, mask2, sig, ztol=vmean * 1.6)
        nrm = sm[..., 0:3]; albedo_s = sm[..., 3:6]; ao = sm[..., 6]
        albedo = np.where(mask2[..., None], 0.25 * albedo_s + 0.75 * albedo, albedo_s)
        nrm /= np.maximum(np.linalg.norm(nrm, axis=2, keepdims=True), 1e-6)
        # rounded silhouette: blur the coverage and re-threshold softly
        bm = blur(mask2.astype(np.float32), 0.45 * vox_px)
        alpha = np.clip((bm - 0.3) / 0.4, 0, 1); alpha = alpha * alpha * (3 - 2 * alpha)
        alpha = np.maximum(alpha, 0)
        # screen-space AO from the depth buffer (toward viewer = larger depth)
        dfill = np.where(mask2, depth, depth[mask2].min() if mask2.any() else 0)
        sao = np.zeros_like(depth); cnt = 0
        for r in (0.6 * vox_px, 1.4 * vox_px):
            for a in range(8):
                dx = int(round(math.cos(a * math.pi / 4) * r)); dy = int(round(math.sin(a * math.pi / 4) * r))
                sh = np.roll(np.roll(dfill, dy, 0), dx, 1)
                sao += np.clip((sh - depth - 0.15 * vmean) / (1.2 * vmean), 0, 1); cnt += 1
        sao /= cnt
        ao = ao * (1 - 0.55 * sao)
    # ---- lighting (linear)
    L = np.array(light, np.float64); L /= np.linalg.norm(L)
    Lf = np.array([0.7, -0.3, 0.35]); Lf /= np.linalg.norm(Lf)          # cool fill from the right
    Lr = np.array([0.35, 0.8, 0.45]); Lr /= np.linalg.norm(Lr)          # rim from behind
    V = toward
    lt = lights or {}
    key = np.array(lt.get('key', (1.00, 0.93, 0.82)), np.float32) * 1.0
    fill = np.array(lt.get('fill', (0.30, 0.38, 0.52)), np.float32) * 0.50
    rim = np.array(lt.get('rim', (0.7, 0.8, 1.0)), np.float32) * lt.get('rim_k', 0.35)
    sky = np.array([0.20, 0.22, 0.27], np.float32); gnd = np.array([0.10, 0.07, 0.045], np.float32)
    nz = nrm[..., 2:3]
    amb = (gnd + (sky - gnd) * (0.5 + 0.5 * nz))
    dk = np.clip(np.einsum('hwc,c->hw', nrm, L.astype(np.float32)), 0, 1)[..., None]
    df = np.clip(np.einsum('hwc,c->hw', nrm, Lf.astype(np.float32)), 0, 1)[..., None]
    dr = np.clip(np.einsum('hwc,c->hw', nrm, Lr.astype(np.float32)), 0, 1)[..., None]
    col = albedo * (amb * ao[..., None] + key * dk * (0.35 + 0.65 * ao[..., None]) + fill * df + rim * dr)
    if mode != 'plain':
        Hv = L + V; Hv /= np.linalg.norm(Hv)
        spec = np.clip(np.einsum('hwc,c->hw', nrm, Hv.astype(np.float32)), 0, 1) ** 28
        col = col + (0.10 * spec * ao)[..., None] * key
    col = col * mask2[..., None] if mode == 'plain' else col
    # tone: slight filmic shoulder
    col = col * float(lt.get('exposure', 1.0))
    col = col / (1 + 0.15 * col)
    # ---- downsample to final (premultiplied)
    a = alpha if mode != 'plain' else mask2.astype(np.float32)
    pm = (col * a[..., None]).reshape(Hh, ss, W, ss, 3).mean((1, 3))
    am = a.reshape(Hh, ss, W, ss).mean((1, 3))
    # ---- backdrop + shadow
    if backdrop is None:
        from backdrop import make
        backdrop, horizon = make(W, Hh)
    bgl = srgb2lin(backdrop)
    if ground_shadow:
        zmin = pos[:, 2].min() - hover * (pos[:, 2].max() - pos[:, 2].min())
        sh = np.zeros((Hh * 2, W * 2), np.float32); ct = np.zeros_like(sh)
        step = max(1, n_vox // 60000)
        P = pos[::step]
        for (arr, dirv, wgt) in ((sh, L, 1.0), (ct, np.array([0, 0, 1.0]), 1.0)):
            t = (P[:, 2] - zmin) / dirv[2]
            gxy = P[:, :2] - dirv[:2] * t[:, None]
            gx = (ox + gxy[:, 0] * S) / ss * 2
            gy = (oy - (gxy[:, 1] * se + zmin * ce) * S) / ss * 2
            ix = np.clip(gx.astype(int), 0, W * 2 - 1); iy = np.clip(gy.astype(int), 0, Hh * 2 - 1)
            np.add.at(arr, (iy, ix), 1.0)
        dens = 1.0 / max(1.0, (vox_px / ss) ** 2 * 0.55)
        shb = blur(sh * dens, max(2.0, 0.55 * vox_px / ss * 2 * 0.9))
        ctb = blur(ct * dens, max(1.5, 0.35 * vox_px / ss * 2))
        # squash contact so it hugs the footprint; shadow strength saturates
        sh_a = 1 - np.exp(-shb * 2.2); ct_a = 1 - np.exp(-ctb * 2.8)
        dark = 1 - np.clip(0.60 * sh_a + 0.35 * ct_a, 0, 0.8)
        dark = dark.reshape(Hh, 2, W, 2).mean((1, 3))
        if horizon is not None:     # shadows only on the floor
            rowmask = (np.arange(Hh) >= horizon * 0.93)[:, None]
            dark = np.where(rowmask, dark, 1.0)
        bgl = bgl * dark[..., None]
    outl = pm + bgl * (1 - am[..., None])
    if overlay is not None:
        def proj(P):
            P = np.asarray(P, np.float64).reshape(-1, 3)
            return (ox + P[:, 0] * S) / ss, (oy - (P[:, 1] * se + P[:, 2] * ce) * S) / ss
        ov = overlay(proj, pos, (W, Hh))
        if ov is not None:
            add, oa, orgb = ov
            if oa is not None:
                outl = outl * (1 - oa[..., None]) + srgb2lin(orgb) * oa[..., None]
            if add is not None:
                outl = outl + add
    return np.clip(lin2srgb(outl), 0, 255).astype(np.uint8), dict(alpha=am, scale=scale, vox_px_final=vox_px / ss, voxels=n_vox, faces=nf)
