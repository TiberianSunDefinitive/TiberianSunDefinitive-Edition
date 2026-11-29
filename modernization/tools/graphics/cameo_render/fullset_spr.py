"""fullset_spr -- sprite subjects of the full set (structures, infantry, walkers) and the 'original cameo on the new backdrop' alternative.

Sprite route: layers (the game's SHP frames, house colour re-applied from the mask) are composed on the SHP canvas, cropped to
the subject, scaled so it fills the frame like the original cameo's subject does, and placed on the faction backdrop with a soft
shadow.  Scaling = pixel-art Scale2x passes (as many as fit under the target factor) then sharp-bilinear to the exact size.
Alternative route: the original 64x48 cameo, subject cut from its old backdrop by origmask (colour classifier), 4x with the same
pixel-art scaler, composited on the new backdrop.  No generative / AI image models anywhere.
"""
import os, sys, json, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import vox_render as vr, sprite_up as su, cameolib as cl, origmask as om, themes, specs, post, cutout
vc = vr.vc
post.apply_house_ramps()

W, H = 256, 192
GFX = cl.GFX


def srgb(a):
    return vr.srgb2lin(a)


def unsrgb(a):
    return vr.lin2srgb(a)


# ---------------------------------------------------------------- loading
def _hsv(side):
    return side if isinstance(side, tuple) else vc.HOUSES[side]


def _frame_rgba(folder, i, side):
    base = os.path.join(folder, 'frame_%04d' % i)
    if not os.path.exists(base + '.png'):
        return None
    im = np.array(Image.open(base + '.png').convert('RGBA')).astype(np.float32)
    rgb = im[..., :3] / 255.0; a = im[..., 3] / 255.0
    mp = base + '_mask.png'
    if os.path.exists(mp) and side:
        pal = vc.house_palette(vc.load_palette('UNITTEM.PAL'), _hsv(side))
        m = np.array(Image.open(mp).convert('L')).astype(np.float32)
        idx = np.clip(np.rint(m / 16.0) + 15, 16, 31).astype(int)
        rgb = np.where((m > 0)[..., None], pal[idx] / 255.0, rgb)
    return rgb, a


_META = {}
_RAW = {}


def _raw_frames(folder):
    """decode the raw .SHP kept in an extracted folder (used for anims and bibs, whose extracted PNGs carry the wrong palette)."""
    if folder not in _RAW:
        sys.path.insert(0, cl.TOOLS_GFX); sys.path.insert(0, os.path.join(cl.ROOT, 'tools', 'mix'))
        import gcommon as gc
        name = os.path.basename(folder)
        d = open(os.path.join(folder, name + '.SHP'), 'rb').read()
        _RAW[folder] = gc.read_shp(d)
    return _RAW[folder]


def _frame_raw(folder, i, side):
    W_, H_, fr = _raw_frames(folder)
    f = fr[i]
    w, h = f['w'], f['h']
    pix = np.frombuffer(bytes(f['pix']), np.uint8).reshape(h, w)
    base = vc.load_palette('UNITTEM.PAL')
    pal = vc.house_palette(base, _hsv(side)) if side else base
    rgb = pal[pix] / 255.0
    a = (pix != 0).astype(np.float32)
    return rgb.astype(np.float32), a, f['x'], f['y']


def _meta(folder):
    if folder not in _META:
        _META[folder] = json.load(open(os.path.join(folder, 'meta.json')))
    return _META[folder]


def compose_layers(layers, side, shadow=None):
    """layers: list of dict(shp=<.SHP folder>, frame=i, dx=0, dy=0). Returns premultiplied RGBA float (h,w,4) and a shadow
    alpha (h,w) on one common canvas."""
    items = []
    for L in layers:
        if L.get('raw'):
            rgb, a, fx, fy = _frame_raw(L['shp'], L['frame'], side)
            items.append((fx + L.get('dx', 0), fy + L.get('dy', 0), rgb, a))
            continue
        meta = _meta(L['shp']); fr = meta['frames'][L['frame']]
        f = _frame_rgba(L['shp'], L['frame'], side if L.get('house', True) else None)
        if f is None:
            continue
        items.append((fr['x'] + L.get('dx', 0), fr['y'] + L.get('dy', 0), f[0], f[1]))
    sh_items = []
    for S_ in (shadow or []):
        meta = _meta(S_['shp']); fr = meta['frames'][S_['frame']]
        sp = os.path.join(S_['shp'], 'shadow', 'frame_%04d.png' % S_['frame']) if S_.get('sub') else os.path.join(S_['shp'], 'frame_%04d.png' % S_['frame'])
        if os.path.exists(sp):
            a = np.array(Image.open(sp).convert('RGBA')).astype(np.float32)[..., 3] / 255.0
            sh_items.append((fr['x'] + S_.get('dx', 0), fr['y'] + S_.get('dy', 0), a))
    xs0 = [i[0] for i in items] + [s[0] for s in sh_items]; ys0 = [i[1] for i in items] + [s[1] for s in sh_items]
    allx0, ally0 = min(xs0), min(ys0)
    allx1 = max([i[0] + i[2].shape[1] for i in items] + [s[0] + s[2].shape[1] for s in sh_items])
    ally1 = max([i[1] + i[2].shape[0] for i in items] + [s[1] + s[2].shape[0] for s in sh_items])
    cw, ch = allx1 - allx0, ally1 - ally0
    cv = np.zeros((ch, cw, 4), np.float32)
    for (x, y, rgb, a) in items:
        x -= allx0; y -= ally0; h, w = a.shape
        dst = cv[y:y + h, x:x + w]
        src = np.concatenate([rgb * a[..., None], a[..., None]], 2)
        cv[y:y + h, x:x + w] = src + dst * (1 - a[..., None])
    sh = np.zeros((ch, cw), np.float32)
    for (x, y, a) in sh_items:
        x -= allx0; y -= ally0; h, w = a.shape
        sh[y:y + h, x:x + w] = np.maximum(sh[y:y + h, x:x + w], a)
    return cv, sh


# ---------------------------------------------------------------- scaling
def pixel_scale(prem, f, band=0.32):
    """premultiplied RGBA float. Scale2x passes while 2**n <= f (max 3), then sharp-bilinear to round(size*f)."""
    h0, w0 = prem.shape[:2]
    n = min(int(math.floor(math.log2(max(f, 1.0)) + 1e-6)), 3)
    t = prem
    for _ in range(n):
        t = su.scale2x(t)
    tw, th = int(round(w0 * f)), int(round(h0 * f))
    if (th, tw) != t.shape[:2]:
        t = su.sharp_bilinear(t, tw, th, band)
    t = t.copy()
    t[..., 3] = np.clip(t[..., 3], 0, 1)
    t[..., :3] = np.minimum(t[..., :3], t[..., 3:4])
    return t, n


def scale_alpha(a, tw, th):
    im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).resize((tw, th), Image.BILINEAR)
    return np.array(im).astype(np.float32) / 255.0


# ---------------------------------------------------------------- composite on backdrop
def composite(sub, SA, bg, hz, shadow_k=0.55, finish=True):
    """sub: premult RGBA (H,W,4) already positioned on the 256x192 frame; SA: shadow alpha (H,W) or None (synthetic)."""
    canvas = srgb(bg)
    if finish:           # defringe: edge colours come from the solid interior, alpha eroded by half a pixel
        a0 = np.clip(sub[..., 3], 0, 1)
        rgb0 = np.clip(sub[..., :3] / np.maximum(a0[..., None], 1e-4), 0, 1)
        rgb1, a1 = post.defringe(rgb0, a0)
        sub = np.concatenate([rgb1 * a1[..., None], a1[..., None]], 2)
    A = sub[..., 3]
    if SA is None:
        ys, xs = np.nonzero(A > 0.5)
        SA = np.zeros((H, W), np.float32)
        if len(xs):
            yb = ys.max() + 1; top = ys.min()
            rows = max(4, int((yb - top) * 0.24))
            foot = np.zeros_like(A); foot[max(0, yb - rows):yb] = A[max(0, yb - rows):yb]
            cast = np.roll(vr.blur(foot, 0.012 * W), int(0.04 * W), 1)
            yy = np.arange(H)[:, None]; xx = np.arange(W)[None, :]
            cx = (xs.min() + xs.max()) / 2 + 0.03 * W; wd = (xs.max() - xs.min()) / 2 + 4
            e = np.exp(-(((xx - cx) / wd) ** 2 + ((yy - (yb - 2)) / max(6, (yb - top) * 0.07)) ** 2) * 1.6)
            SA = np.clip(np.maximum(cast * 0.8, e * 0.9), 0, 1)
    floor = (np.arange(H) >= hz * 0.97)[:, None]
    canvas = canvas * (1 - shadow_k * np.clip(SA, 0, 1) * floor)[..., None]
    a = sub[..., 3:4]
    lin = srgb(np.clip(sub[..., :3] / np.maximum(a, 1e-4), 0, 1) * 255.0) * a        # subject colour to linear light, re-premultiplied
    out = lin + canvas * (1 - a)
    img = np.clip(unsrgb(out), 0, 255).astype(np.uint8)
    return (post.finish(img, sub[..., 3]) if finish else img), sub[..., 3]


def paste(up, x0, y0, extra=None):
    """paste premult RGBA / alpha arrays onto the frame at integer offset; returns (sub, extra_on_frame)."""
    th, tw = up.shape[:2]
    sub = np.zeros((H, W, 4), np.float32)
    ys0, xs0 = max(0, y0), max(0, x0); ye, xe = min(H, y0 + th), min(W, x0 + tw)
    if ye > ys0 and xe > xs0:
        sub[ys0:ye, xs0:xe] = up[ys0 - y0:ye - y0, xs0 - x0:xe - x0]
    ex = None
    if extra is not None:
        ex = np.zeros((H, W), np.float32)
        eh, ew = extra.shape
        ys0, xs0 = max(0, y0), max(0, x0); ye, xe = min(H, y0 + eh), min(W, x0 + ew)
        if ye > ys0 and xe > xs0:
            ex[ys0:ye, xs0:xe] = extra[ys0 - y0:ye - y0, xs0 - x0:xe - x0]
    return sub, ex


# ---------------------------------------------------------------- target size from the original cameo
def target_for(cam, kind=None):
    b = om.target_box(cam)
    if b is None:
        return (0.9, 0.8, 0.5, 0.9) if kind != 'bld' else (0.92, 0.84, 0.5, 0.93)
    x0, y0, x1, y1 = b
    w = (x1 - x0) / 64.0; h = (y1 - y0) / 48.0
    cx = (x0 + x1) / 128.0
    base = min(0.95, max(0.72, y1 / 48.0 - 0.01))
    if kind == 'bld':          # structures: the originals fill nearly the whole width, so fill ~92 percent of it
        return (0.92, 0.84, 0.5, 0.93)
    return (min(0.96, max(0.35, w * 1.1)), min(0.90, max(0.35, h * 1.1)), min(0.62, max(0.38, cx)), base)


def recolor_silo(cv):
    """dark brown, low-saturation sprite pixels in the upper 62 percent (the dome) -> blue-grey of the same luminance."""
    a = cv[..., 3]; ys, xs = np.nonzero(a > 0.05)
    ytop, ybot = ys.min(), ys.max(); lim = ytop + 0.62 * (ybot - ytop)
    rgb = cv[..., :3] / np.maximum(a[..., None], 1e-4)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    L = 0.299 * r + 0.587 * g + 0.114 * b
    mx = rgb.max(2); sat = (mx - rgb.min(2)) / np.maximum(mx, 1e-4)
    rows = np.arange(cv.shape[0])[:, None] * np.ones((1, cv.shape[1]))
    m = (a > 0.5) & (r >= g) & (g >= b) & (sat > 0.18) & (sat < 0.75) & (L < 0.46) & (rows < lim)
    tint = np.stack([L * 0.82 + 0.02, L * 0.94 + 0.03, L * 1.22 + 0.06], 2)
    out = np.where(m[..., None], tint, rgb)
    res = cv.copy(); res[..., :3] = np.clip(out, 0, 1) * a[..., None]
    return res


def build_sprite(cam, spec):
    side = spec.get('hsv') or specs.SIDE[cam]; theme = specs.THEME[cam]
    bg, hz = themes.make(theme, 'ground', W, H)
    cv, sh = compose_layers(spec['layers'], side, spec.get('shadow'))
    if spec.get('recolor') == 'silo_dome':
        cv = recolor_silo(cv)
    a = cv[..., 3]
    ys, xs = np.nonzero(a > 0.05)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    fw, fh, cxo, base = target_for(cam, spec.get('kind'))
    if 'fit' in spec:
        fw, fh = spec['fit']
    if 'base' in spec:
        base = spec['base']
    if 'cx' in spec:
        cxo = spec['cx']
    f = max(1.0, min(fw * W / (x1 - x0), fh * H / (y1 - y0)))
    f = min(f, spec.get('maxf', 12.0))
    has_sh = spec.get('shadow') and (sh > 0.05).any()
    if has_sh:
        sy, sx = np.nonzero(sh > 0.05)
        ux0, ux1, uy0, uy1 = min(x0, sx.min()), max(x1, sx.max() + 1), min(y0, sy.min()), max(y1, sy.max() + 1)
    else:
        ux0, ux1, uy0, uy1 = x0, x1, y0, y1
    big = cv[uy0:uy1, ux0:ux1]
    up, n2x = pixel_scale(big, f, 0.32)
    shu = scale_alpha(sh[uy0:uy1, ux0:ux1], up.shape[1], up.shape[0]) if has_sh else None
    # position: subject box (x0..x1, y0..y1) centred at cxo, bottom at base
    bw = (x1 - x0) * f; bottom_off = (uy1 - y1) * f
    left = int(round(cxo * W - bw / 2 - (x0 - ux0) * f)); top = int(round(base * H - (y1 - uy0) * f))
    sub, shf = paste(up, left, top, shu)
    if shf is not None:
        shf = vr.blur(shf, max(0.8, 0.35 * f))
    img, _a = composite(sub, shf, bg, hz)
    if spec.get('beam'):
        img = add_beam(img, _a, theme, spec['beam'])
    return img, dict(f=f, n2x=n2x, src=(x1 - x0, y1 - y0), shadow='sprite' if has_sh else 'synthetic')


# ---------------------------------------------------------------- light beam (Light Tower cameos show the beam)
def add_beam(img, A, theme, spec):
    """soft additive cone from the lamp (spec: lamp position in fractions of the subject bbox, angle in degrees, length in px)."""
    ys, xs = np.nonzero(A > 0.5)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    lx = x0 + spec['lamp'][0] * (x1 - x0); ly = y0 + spec['lamp'][1] * (y1 - y0)
    ang = math.radians(spec['angle']); L = spec['length']
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = xx - lx, yy - ly
    t = dx * math.cos(ang) + dy * math.sin(ang)
    n = -dx * math.sin(ang) + dy * math.cos(ang)
    half = 2.0 + 0.30 * np.clip(t, 0, None)
    cone = np.clip(t, 0, None) > 0
    prof = np.exp(-(n / half) ** 2 * 1.4) * np.exp(-np.clip(t, 0, None) / (L * 0.55)) * cone * (t < L * 1.3)
    prof = vr.blur(prof.astype(np.float32), 1.0)
    col = np.array((255, 232, 170) if theme == 'gdi' else (255, 120, 90), np.float32) / 255.0
    f = srgb(img.astype(np.float32)) + (0.55 * prof)[..., None] * (1 - A[..., None]) * col[None, None] * 0.9
    f = np.clip(unsrgb(f), 0, 255).astype(np.uint8)
    # lamp flare
    g = np.exp(-((xx - lx) ** 2 + (yy - ly) ** 2) / (2 * 2.6 ** 2))
    f = np.clip(f.astype(np.float32) + (g * 170)[..., None] * col[None, None], 0, 255).astype(np.uint8)
    return f


# ---------------------------------------------------------------- the alternative: original cameo, new backdrop
ALT_CLOSE = dict(MEMPICON=4, SUBTICON=3, LPSTICON=3, PLTICON=2, SAMICON=2, JUGGICON=2, TWR1ICON=3, TWR2ICON=2, TWR3ICON=3, RAD1ICON=2, RAD2ICON=2, RAD3ICON=2, TURBICON=1)    # wider closing where black subject parts sit on the black old wall
ALT_PEEL = dict(TWR1ICON=9, TWR2ICON=9, TWR3ICON=9, RAD1ICON=6, RAD2ICON=6, RAD3ICON=6, TURBICON=6, PAVEICON=6)
ALT_KEEP = {      # per-cameo extra rule on the cut-out: function(im float 0..255 (48,64,3), mask) -> mask
}


def _pave_filter(im, m):
    mx = im.max(2); mn = im.min(2)
    sat = (mx - mn) / np.maximum(mx, 1)
    L = 0.299 * im[..., 0] + 0.587 * im[..., 1] + 0.114 * im[..., 2]
    top = m & (sat < 0.20) & (L > 38)           # the grey slab; the brown dark soil under it is dropped
    lab, sizes = om._components(top)
    if len(sizes) > 1:
        top = lab == (int(np.argmax(sizes[1:])) + 1)
    top = om.fill_holes(om._ero(om._dil(top, 1), 1))
    return top


ALT_KEEP['PAVEICON'] = _pave_filter


def _hull_filter(im, m):
    """dark tracked vehicle on the dark old floor: its black lower half matches the backdrop, so take the convex hull of the
    solid parts (monotone chain) and shave the hull by one pixel."""
    from PIL import Image, ImageDraw
    lab, sizes = om._components(m)
    keep = sizes >= 25; keep[0] = False
    ys, xs = np.nonzero(keep[lab])
    pts = sorted(set(zip(xs.tolist(), ys.tolist())))

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo = []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    up = []
    for p in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0:
            up.pop()
        up.append(p)
    hull = lo[:-1] + up[:-1]
    img = Image.new('L', (m.shape[1], m.shape[0]), 0)
    ImageDraw.Draw(img).polygon([(x + 0.5, y + 0.5) for x, y in hull], fill=255)
    return om._ero(np.array(img) > 0, 1) | m


ALT_KEEP['MEMPICON'] = _hull_filter


def _detn_filter(im, m):
    """keep only the droid (largest component); the reticle is redrawn as a clean vector overlay."""
    lab, sizes = om._components(m)
    big = lab == (int(np.argmax(sizes[1:])) + 1)
    return om.fill_holes(big)


ALT_KEEP['DETNICON'] = _detn_filter


def draw_reticle(img, cx, cy, r, squash=0.72):
    """clean vector reticle (perspective-squashed ring): thin ring, tick marks, white crosshair, red sector, as in the original."""
    from PIL import Image, ImageDraw
    ss = 4
    im = Image.fromarray(img).convert('RGBA').resize((W * ss, H * ss), Image.LANCZOS)
    ov = Image.new('RGBA', im.size, (0, 0, 0, 0)); d = ImageDraw.Draw(ov)
    c = (cx * ss, cy * ss); R = r * ss; Ry = R * squash
    d.pieslice([c[0] - R, c[1] - Ry, c[0] + R, c[1] + Ry], 180, 270, fill=(214, 24, 24, 235))
    d.ellipse([c[0] - R, c[1] - Ry, c[0] + R, c[1] + Ry], outline=(235, 235, 235, 200), width=int(1.2 * ss))
    for k in range(12):
        a = math.radians(k * 30); ca, sa = math.cos(a), math.sin(a)
        d.line([(c[0] + ca * R * 0.88, c[1] + sa * Ry * 0.88), (c[0] + ca * R * 1.08, c[1] + sa * Ry * 1.08)], fill=(235, 235, 235, 220), width=int(1.2 * ss))
    d.line([(c[0] - R, c[1]), (c[0] + R, c[1])], fill=(250, 250, 250, 240), width=int(1.4 * ss))
    d.line([(c[0], c[1] - Ry), (c[0], c[1] + Ry)], fill=(250, 250, 250, 240), width=int(1.4 * ss))
    out = Image.alpha_composite(im, ov).convert('RGB').resize((W, H), Image.LANCZOS)
    return np.array(out)


def build_alt(cam):
    theme = specs.THEME[cam]
    bg, hz = themes.make(theme, 'ground', W, H)
    im255 = np.array(cl.orig_cameo(cam)).astype(np.float32)
    im = im255 / 255.0
    region, cinfo = cutout.cutout(cam, close=ALT_CLOSE.get(cam, 1), peel=ALT_PEEL.get(cam, 3))
    if cam in ALT_KEEP:
        region = ALT_KEEP[cam](im255, region)
    alpha = region.astype(np.float32)
    prem = np.concatenate([im * alpha[..., None], alpha[..., None]], 2)
    up, n2x = pixel_scale(prem, 4.0, 0.30)
    a = vr.blur(up[..., 3], 0.7); a = np.clip((a - 0.25) / 0.5, 0, 1)
    rgb = np.clip(up[..., :3] / np.maximum(up[..., 3:4], 1e-3), 0, 1)
    sub = np.concatenate([rgb * a[..., None], a[..., None]], 2)
    img, A = composite(sub, None, bg, hz)
    if cam == 'DETNICON':
        img = draw_reticle(img, 201, 80, 40)
    return img, dict(kind=cinfo['kind'])


# ---------------------------------------------------------------- procedural sandbags (no usable sprite; the cameo's bags share the floor's colours)
def build_sbag(cam):
    """two courses of rounded 'pillow' sandbags as a height field: lit, ambient-occluded, stitched, drawn back to front at 4x and
    box-downsampled, then composited like every other subject.  Colours come from the original cameo's bag palette."""
    theme = specs.THEME[cam]
    bg, hz = themes.make(theme, 'ground', W, H)
    ss = 4
    HH, WW = H * ss, W * ss
    rng = np.random.RandomState(5)
    col = np.zeros((HH, WW, 3), np.float32); alpha = np.zeros((HH, WW), np.float32)
    yy, xx = np.mgrid[0:HH, 0:WW].astype(np.float32)
    ang = math.radians(22.0); d = np.array([math.cos(ang), math.sin(ang)], np.float32); pdir = np.array([-d[1], d[0]], np.float32)
    a_, b_ = 40.0 * ss, 29.0 * ss; sp = 58.0 * ss; zh = 15.0 * ss
    L = np.array([-0.5, -0.55, 0.67], np.float32); L /= np.linalg.norm(L)
    base_cols = [np.array(c, np.float32) for c in ((164, 138, 86), (150, 126, 80), (172, 146, 92), (140, 118, 76))]
    bags = []
    c0 = np.array([WW * 0.5, HH * 0.64], np.float32)
    for i in range(4):
        bags.append((c0 + d * (i - 1.5) * sp, 0))
    for i in range(3):
        bags.append((c0 + d * (i - 1.0) * sp - np.array([0, 1.55 * zh * 1.6], np.float32) + pdir * 0.0, 1))
    bags.sort(key=lambda t: (t[1], t[0][1]))
    for k, (c, course) in enumerate(bags):
        u = (xx - c[0]) * d[0] + (yy - c[1]) * d[1]
        v = (xx - c[0]) * pdir[0] + (yy - c[1]) * pdir[1]
        n_ = 3.2
        r = (np.abs(u / a_) ** n_ + np.abs(v / b_) ** n_) ** (1 / n_)
        inside = r < 1.0
        if not inside.any():
            continue
        z = np.sqrt(np.clip(1 - r ** 2, 0, 1)) * zh
        gy, gx = np.gradient(vr.blur(z, 1.2 * ss))
        nrm = np.stack([-gx, -gy, np.full_like(gx, 1.0)], 2)
        nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
        diff = np.clip(nrm @ L, 0, 1)
        ao = 0.50 + 0.50 * np.clip(np.sqrt(np.clip(1 - r ** 2, 0, 1)) * 1.6, 0, 1)
        noise = vr.blur(rng.rand(HH, WW).astype(np.float32), 0.9 * ss * 0.5)
        noise = (noise - noise.mean()) / (noise.std() + 1e-6)
        alb = base_cols[k % 4][None, None] * (1 + 0.10 * noise[..., None])
        # stitched tie at both ends and a crease along the middle
        tie = (np.abs(np.abs(u / a_) - 0.80) < 0.035) & (np.abs(v / b_) < 0.7)
        crease = (np.abs(v / b_) < 0.05) & (np.abs(u / a_) < 0.6)
        alb = np.where(tie[..., None], alb * np.array([0.86, 0.74, 0.68], np.float32), alb)
        alb = np.where(crease[..., None], alb * 0.82, alb)
        shade = (0.30 + 0.85 * diff) * ao
        c_ = np.clip(alb * shade[..., None], 0, 255)
        a = np.clip((1.0 - r) * 14.0, 0, 1) * inside
        col = col * (1 - a[..., None]) + c_ * a[..., None]
        alpha = np.maximum(alpha * (1 - a) + a, a)
    pm = (col / 255.0 * alpha[..., None])
    prem = np.concatenate([pm, alpha[..., None]], 2).reshape(H, ss, W, ss, 4).mean((1, 3)).astype(np.float32)
    img, A = composite(prem, None, bg, hz)
    return img, dict(kind='procedural')
