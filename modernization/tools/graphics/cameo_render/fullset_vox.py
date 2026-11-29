"""fullset_vox -- voxel subjects of the full set: render with the smoothed renderer on the faction backdrop, framed like the original.

Second pass additions: per-cameo palette fixes (dark launcher tubes lifted, cockpit glass desaturated, Nod greys darkened),
procedural overlays for things the game voxel does not contain (Harpy rotor disc, Stealth Generator dome glow, Stealth Tank lights),
framing clamp (6-px margin on every side), 6x supersampling and the shared post-process (outline + unsharp).
"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw
import vox_render as vr, voxset as vs, cameolib as cl, origmask as om, themes, specs, post

post.apply_house_ramps()
W, H = 256, 192  # module-level so tests may shrink them
MARGIN = 6
NOD_HSV = post.NOD_HSV

# pose overrides: cameo -> dict(heading, elev, fit=(w,h), center=(x,y), frame=?, ...) ; defaults are heading 208, elev 42 (aircraft 215/24)
POSE = {
    'ARTYICON': dict(heading=30, elev=34),
    'STNKICON': dict(heading=198, elev=27),
    'HMECICON': dict(heading=218, elev=30),
    'SUBTICON': dict(heading=210, elev=32),
    'HOVRICON': dict(heading=215, elev=36),
    'APCHICON': dict(heading=215, elev=30, fit=(0.74, 0.62), center=(0.5, 0.66)),
    'PROICON': dict(heading=205, elev=34),
}


# ---------------------------------------------------------------- palette fixes
def pal_nod(pal):
    """Nod greys are charcoal in the cameos: scale the neutral grey ramp (not the remap rows 16-31) down."""
    for i in range(32, 96):
        r, g, b = pal[i]
        if abs(r - g) < 6 and abs(g - b) < 6:
            pal[i] = pal[i] * 0.66
    return pal


def pal_lift_dark(pal):
    """give near-black indices a floor (about 25 percent luminance) with a faint warm tint so launcher tubes read as metal boxes."""
    for i in range(32, 256):
        r, g, b = pal[i]
        L = 0.299 * r + 0.587 * g + 0.114 * b
        if L < 64:
            t = (64 - L) / 64.0
            pal[i] = pal[i] * (1 - t) + np.array([104, 62, 52], np.float32) * t
    return pal


def pal_glass(pal):
    """cockpit glass: saturated blue / violet indices become a dark desaturated blue-grey."""
    for i in range(32, 256):
        r, g, b = pal[i]
        if b > r + 24 and b > g + 8:
            L = 0.299 * r + 0.587 * g + 0.114 * b
            pal[i] = np.array([40, 52, 66], np.float32) * (0.7 + L / 255.0)
    return pal


def _chain(*fs):
    def f(p):
        for g in fs:
            p = g(p)
        return p
    return f


# ---------------------------------------------------------------- overlays
def _soft_layer(size, drawfn, ss=4, blur=0.0):
    w, h = size
    im = Image.new('L', (w * ss, h * ss), 0)
    d = ImageDraw.Draw(im)
    drawfn(d, ss)
    im = im.resize((w, h), Image.LANCZOS)
    a = np.array(im).astype(np.float32) / 255.0
    return vr.blur(a, blur) if blur > 0 else a


def glow(points_fn, color, radius, strength):
    """additive glow (linear light) at world points chosen by points_fn(pos) -> (n,3)."""
    def ov(proj, pos, size):
        w, h = size
        P = points_fn(pos)
        px, py = proj(P)
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        add = np.zeros((h, w, 3), np.float32)
        c = vr.srgb2lin(np.array(color, np.float32))
        for x, y in zip(px, py):
            g = np.exp(-(((xx - x) ** 2 + (yy - y) ** 2) / (2 * radius ** 2)))
            core = np.exp(-(((xx - x) ** 2 + (yy - y) ** 2) / (2 * (radius * 0.35) ** 2)))
            add += (g * strength + core * strength * 1.3)[..., None] * c[None, None]
        return add, None, None
    return ov


def sphere_and_glow(points_fn, radius, base, strength):
    """a small emissive dome: opaque shaded sphere in `base` colour + additive halo."""
    def ov(proj, pos, size):
        w, h = size
        P = points_fn(pos)
        px, py = proj(P)
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        oa = np.zeros((h, w), np.float32); orgb = np.zeros((h, w, 3), np.float32)
        add = np.zeros((h, w, 3), np.float32)
        c = vr.srgb2lin(np.array(base, np.float32))
        for x, y in zip(px, py):
            dx = (xx - x) / radius; dy = (yy - y) / radius
            r2 = dx * dx + dy * dy
            a = np.clip((1 - r2) * radius * 1.2, 0, 1)
            nz = np.sqrt(np.clip(1 - r2, 0, 1))
            lum = 0.45 + 0.75 * np.clip(nz * 0.7 - dx * 0.35 - dy * 0.45, 0, 1)
            col = np.clip(np.array(base, np.float32)[None, None] * lum[..., None] + 90 * np.clip((nz - 0.8) * 5, 0, 1)[..., None] * np.array([0.6, 0.8, 1.0], np.float32), 0, 255)
            orgb = np.where((a > oa)[..., None], col, orgb); oa = np.maximum(oa, a * 0.95)
            g = np.exp(-(r2 * radius ** 2) / (2 * (radius * 1.6) ** 2))
            add += (g * strength)[..., None] * c[None, None]
        return add, oa, orgb
    return ov


def rotor_overlay(radius_k=0.29, blade_deg=38.0):
    """a rotor the game voxel does not carry: translucent disc, motion-blurred blades and a hub, over the mast."""
    def ov(proj, pos, size):
        w, h = size
        z = pos[:, 2]
        top = pos[z > np.percentile(z, 82)]
        cx, cy = top[:, 0].mean(), top[:, 1].mean()
        zt = float(np.percentile(z, 99)) + 0.06 * float(np.ptp(pos[:, :2], axis=0).max())
        xy = pos[:, :2] - pos[:, :2].mean(0)
        u, s_, vt = np.linalg.svd(xy, full_matrices=False)
        L = float(np.ptp(xy @ vt[0]))
        R = radius_k * L
        th = np.linspace(0, 2 * np.pi, 96, endpoint=False)
        ring = np.stack([cx + R * np.cos(th), cy + R * np.sin(th), np.full_like(th, zt)], 1)
        rx, ry = proj(ring)
        hx, hy = proj(np.array([[cx, cy, zt]]))
        hx, hy = float(hx[0]), float(hy[0])

        def disc(d, ss):
            d.polygon([(x * ss, y * ss) for x, y in zip(rx, ry)], fill=255)
        disc_a = _soft_layer(size, disc, 4, 0.6)

        def edge(d, ss):
            pts = [(x * ss, y * ss) for x, y in zip(rx, ry)]
            d.line(pts + [pts[0]], fill=255, width=int(1.4 * ss))
        edge_a = _soft_layer(size, edge, 4, 0.5)

        def blades(d, ss):
            for k in (0, 1):
                a0 = math.radians(blade_deg + 180 * k)
                for da in np.linspace(0, math.radians(-24), 7):
                    aa = a0 + da
                    P = np.array([[cx, cy, zt], [cx + R * math.cos(aa), cy + R * math.sin(aa), zt]])
                    bx, by = proj(P)
                    d.line([(bx[0] * ss, by[0] * ss), (bx[1] * ss, by[1] * ss)], fill=int(255 * (0.18 + 0.10 * (1 - abs(da) / math.radians(24)))), width=int(2.4 * ss))
        smear = _soft_layer(size, blades, 4, 0.7)

        def blade_core(d, ss):
            for k in (0, 1):
                a0 = math.radians(blade_deg + 180 * k)
                P = np.array([[cx, cy, zt], [cx + R * math.cos(a0), cy + R * math.sin(a0), zt]])
                bx, by = proj(P)
                d.line([(bx[0] * ss, by[0] * ss), (bx[1] * ss, by[1] * ss)], fill=255, width=int(1.6 * ss))
            d.ellipse([(hx - 2.2) * ss, (hy - 1.4) * ss, (hx + 2.2) * ss, (hy + 1.4) * ss], fill=255)
        core = _soft_layer(size, blade_core, 4, 0.35)
        oa = np.clip(disc_a * 0.06 + edge_a * 0.10 + smear * 0.50 + core * 0.9, 0, 0.92)
        orgb = np.zeros((h, w, 3), np.float32)
        orgb[:] = np.array([198, 204, 214], np.float32)
        orgb = orgb * (1 - core[..., None] * 0.75) + np.array([30, 30, 34], np.float32) * (core[..., None] * 0.75)
        return None, oa, orgb
    return ov


def extremes_glow(color, radius, strength):
    """glow dots at the left-most and right-most voxels (wing-tip sensor lights)."""
    def pts(pos):
        i0 = int(np.argmin(pos[:, 0])); i1 = int(np.argmax(pos[:, 0]))
        return pos[[i0, i1]] + np.array([[0, 0, 0.0]])
    return glow(pts, color, radius, strength)


def top_cluster(pct=92):
    def pts(pos):
        z = pos[:, 2]
        t = pos[z > np.percentile(z, pct)]
        return t.mean(0, keepdims=True)
    return pts


CFG = {
    'HOVRICON': dict(pal_fn=pal_lift_dark, black_lift=0.03, hsv_gdi=True),
    'APCHICON': dict(overlay=rotor_overlay(), pal_fn=lambda p: p, exposure=1.35),
    'OBMBICON': dict(pal_fn=pal_glass),
    'PROICON': dict(pal_fn=lambda p: p, exposure=1.3),
    'STNKICON': dict(overlay=extremes_glow((90, 230, 255), 2.6, 0.9)),
    'MSTLICON': dict(overlay=sphere_and_glow(top_cluster(90), 11.0, (70, 130, 230), 1.0)),
}


def target_frame(cam):
    """subject bbox of the ORIGINAL cameo as (cx, cy, w, h) in fractions of the frame, or None when the mask is unusable."""
    b = om.target_box(cam)
    if b is None:
        return None
    x0, y0, x1, y1 = b
    return ((x0 + x1) / 128.0, (y0 + y1) / 96.0, (x1 - x0) / 64.0, (y1 - y0) / 48.0)


def _bbox(a, thr=0.25):
    ys, xs = np.nonzero(a > thr)
    if len(xs) == 0:
        return 0, 0, W, H
    return xs.min(), ys.min(), xs.max() + 1, ys.max() + 1


def render_vox(cam, ss=6, mode='smooth', overrides=None):
    po = dict(heading=215, elev=24) if cam in vs.SKY else dict(heading=208, elev=42)
    po.update(POSE.get(cam, {}))
    if overrides:
        po.update(overrides)
    cfg = CFG.get(cam, {})
    theme = specs.THEME[cam]
    kind = 'sky' if cam in vs.SKY else 'ground'
    bg, hz = themes.make(theme, kind, W, H)
    tf = target_frame(cam)
    if 'fit' in po:
        fit = po['fit']; center = po['center']
    elif tf:
        cx, cy, w, h = tf
        if kind == 'sky':
            fit = (min(0.95, max(0.62, w * 1.12)), min(0.88, max(0.45, h * 1.12)))
        else:
            fit = (min(0.95, max(0.80, w * 1.2)), min(0.90, max(0.72, h * 1.25)))
        center = (cx, min(0.66, max(0.40, cy)))
    else:
        fit = (0.92, 0.76); center = (0.5, 0.58)
    parts = vs.parts(cam)
    if 'frame' in po:
        for p in parts:
            p.frame = po['frame']
    side = specs.SIDE[cam]
    pal_fn = cfg.get('pal_fn')
    if side == 'Nod' and pal_fn is None:
        pal_fn = pal_nod
    elif side == 'Nod' and cam != 'APCHICON' and pal_fn is not pal_nod:
        pal_fn = _chain(pal_fn, pal_nod)
    lights = dict(themes.THEME_INFO[theme])
    if side == 'Nod':
        lights['exposure'] = cfg.get('exposure', 0.62)
    fw, fh = fit
    cxx, cyy = center
    for attempt in range(6):
        mx = MARGIN / W + 0.005; my = MARGIN / H + 0.005
        cxx = min(max(cxx, fw / 2 + mx), 1 - fw / 2 - mx); cyy = min(max(cyy, fh / 2 + my), 1 - fh / 2 - my)
        img, info = vr.render(parts, side, po['heading'], po['elev'], mode, (W, H), ss, fw, fh, (cxx, cyy), bg, hz, 0.0,
                              ground_shadow=(kind == 'ground'), lights=lights,
                              house_hsv=(NOD_HSV if side == 'Nod' else post.GDI_HSV), pal_fn=pal_fn,
                              overlay=cfg.get('overlay'), black_lift=cfg.get('black_lift', 0.0))
        x0, y0, x1, y1 = _bbox(info['alpha'])
        if x0 >= MARGIN and y0 >= MARGIN and x1 <= W - MARGIN and y1 <= H - MARGIN:
            break
        fw *= 0.94; fh *= 0.94
    out = post.finish(img, info['alpha'])
    info['pose'] = dict(heading=po['heading'], elev=po['elev'], fit=(fw, fh), center=(cxx, cyy), bbox=(int(x0), int(y0), int(x1), int(y1)))
    return out, info
