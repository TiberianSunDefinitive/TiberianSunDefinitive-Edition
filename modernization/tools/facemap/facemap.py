#!/usr/bin/env python
"""facemap.py -- offline prototype: per-pixel FACE MAP for isometric building sprites (OpenTS).

Labels: 0 none/transparent, 1 roof (up), 2 left wall (faces screen down-left / south-west),
3 right wall (faces screen down-right / south-east).

Stage 1 (proxy box): box from art.ini Foundation= and Height= projected with the engine's own anchor.
Stage 2 (brightness): histogram likelihood per face + box prior + contrast-sensitive Potts smoothing (ICM).
Nothing here touches the engine or the game data.  See README.md.

  python facemap.py                      # all default samples -> samples\\
  python facemap.py GACNST NATMPL        # chosen rules.ini building names
  python facemap.py --shp X.SHP --foundation 2x2 --height 1 --name X
"""
import os, sys, re, struct, argparse
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = r'C:\Westwood\SUN'
RAW = os.path.join(HERE, 'raw')

# ---- engine constants (verified in OpenTS-src/code: globals.cpp, sun.h, Tactical::Coord_To_Pixel_Absolute) ----
TILE_W, TILE_H, LEVEL_H = 48, 24, 12          # one cell is 48x24 px on screen, one height level 12 px
PAD = 96                                       # working canvas margin so the box may leave the sprite canvas

NONE, ROOF, LEFT, RIGHT = 0, 1, 2, 3
NAMES = {0: 'none', 1: 'roof', 2: 'left', 3: 'right'}
COL = {0: (22, 22, 28), 1: (80, 200, 255), 2: (255, 150, 40), 3: (190, 80, 230)}   # label colours
GREY_OUT = (90, 90, 90)

# palette index classes for brightness judging (UNITTEM.PAL, checked by dumping the palette)
REMAP = (16, 31)                               # house colour ramp
IGNORE_RANGES = [(1, 15), (16, 31), (176, 199), (240, 255)]   # specials, house colour, fire/glow/light, UI colours

DEFAULT_BUILDINGS = ['GACNST', 'GAPOWR', 'GAPILE', 'GAWEAP', 'PROC', 'GARADR', 'NAHAND', 'NATMPL', 'NAOBEL', 'NASAM']


# ------------------------------------------------------------------ data readers
def read_shp(data, frame=0):
    """Decode one frame of a TS SHP. Returns canvas W, H and the frame as (x, y, w, h, pix[h,w] uint8)."""
    z, W, H, n = struct.unpack_from('<4H', data, 0)
    x, y, w, h, flags, r, g, b, a, res, off = struct.unpack_from('<4HI4BII', data, 8 + frame * 24)
    pix = np.zeros((h, w), np.uint8)
    if w and h and off:
        if flags & 2:                                   # row-length prefixed, 0-run RLE
            p = off
            for row in range(h):
                ln = struct.unpack_from('<H', data, p)[0]
                q, end, col = p + 2, p + ln, 0
                while q < end and col < w:
                    v = data[q]; q += 1
                    if v == 0:
                        col += data[q]; q += 1
                    else:
                        pix[row, col] = v; col += 1
                p = end
        else:
            pix[:] = np.frombuffer(data, np.uint8, w * h, off).reshape(h, w)
    return W, H, n, (x, y, w, h, pix)


def load_pal(path):
    d = open(path, 'rb').read()
    return np.array([(d[i * 3] * 255 // 63, d[i * 3 + 1] * 255 // 63, d[i * 3 + 2] * 255 // 63) for i in range(256)], np.uint8)


def read_ini(path):
    secs, cur = {}, None
    for line in open(path, 'r', errors='replace'):
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('['):
            cur = secs.setdefault(line[1:line.index(']')].strip().upper(), {})
        elif cur is not None and '=' in line:
            k, v = line.split('=', 1)
            cur[k.strip().upper()] = v.strip()
    return secs


def resolve_building(name, rules, art, theater='temperate'):
    """rules/art section -> (shp file name, foundation (w,h), height levels, newtheater, remapable)."""
    name = name.upper()
    graphic = rules.get(name, {}).get('IMAGE', name).upper()
    sec = art.get(graphic, art.get(name, {}))
    graphic = sec.get('IMAGE', graphic).upper()
    sec = art.get(graphic, sec)
    fm = re.match(r'(\d+)x(\d+)', sec.get('FOUNDATION', '1x1'))
    found = (int(fm.group(1)), int(fm.group(2))) if fm else (1, 1)
    try:
        height = float(sec.get('HEIGHT', '1'))
    except ValueError:
        height = 1.0
    fn = graphic
    if sec.get('NEWTHEATER', 'no').lower() in ('yes', 'true', '1') and fn[:2] in ('GA', 'NA', 'GT', 'NT', 'CA', 'CT'):
        fn = fn[0] + {'temperate': 'T', 'snow': 'A'}[theater] + fn[2:]      # same rule as ObjectTypeClass::Fetch_Normal_Image
    return fn + '.SHP', found, height, sec.get('REMAPABLE', 'no').lower() in ('yes', 'true', '1'), graphic


# ------------------------------------------------------------------ geometry / stage 1
def poly_mask(shape, pts):
    """Convex polygon coverage at pixel centres (pts in canvas px, any winding)."""
    H, W = shape
    ys, xs = np.mgrid[0:H, 0:W]
    px, py = xs + 0.5, ys + 0.5
    pts = np.array(pts, float)
    area = 0.5 * np.sum(pts[:, 0] * np.roll(pts[:, 1], -1) - np.roll(pts[:, 0], -1) * pts[:, 1])
    s = 1.0 if area > 0 else -1.0
    inside = np.ones(shape, bool)
    for i in range(len(pts)):
        x0, y0 = pts[i]; x1, y1 = pts[(i + 1) % len(pts)]
        inside &= s * ((x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)) >= -1e-9
    return inside


def box_polys(T, fw, fh, hpx, i0=0, j0=0):
    """Faces of the proxy box. T = footprint top vertex (the engine draws the sprite canvas centred on it).
    X axis of the foundation runs down-right on screen, Y axis down-left:  screen = T + ((i-j)*24, (i+j)*12).
    (i0, j0) is an optional cell offset of the box inside the foundation (used by the fit)."""
    tx, ty = T[0] + (i0 - j0) * 24, T[1] + (i0 + j0) * 12
    A = (tx, ty)
    B = (tx + fw * 24, ty + fw * 12)
    C = (tx + (fw - fh) * 24, ty + (fw + fh) * 12)
    D = (tx - fh * 24, ty + fh * 12)
    up = lambda p: (p[0], p[1] - hpx)
    return {ROOF: [up(A), up(B), up(C), up(D)],
            LEFT: [D, C, up(C), up(D)],      # SW face along the D-C edge
            RIGHT: [C, B, up(B), up(C)]}     # SE face along the C-B edge


def fit_box(opaque, T, fw, fh, art_h, hmax=96, fit_height=False):
    """Choose the sub-rectangle of the foundation (cells) and box height (px) whose silhouette best matches the sprite
    silhouette (IoU).  The anchor T is never moved; only the extent inside the foundation and the height are searched.
    Returns (i0, j0, wi, hj, hpx, iou, iou_art) where iou_art is the score of the plain foundation box at art Height."""
    x0 = max(T[0] - fh * 24 - 4, 0); x1 = T[0] + fw * 24 + 4
    y0 = max(T[1] - hmax - 4, 0);    y1 = T[1] + (fw + fh) * 12 + 4
    M = opaque[y0:y1, x0:x1]
    ys, xs = np.mgrid[y0:y1, x0:x1]
    px, py = xs + 0.5, ys + 0.5
    msum = float(M.sum())

    def silhouette(i0, j0, wi, hj, hp):
        tx, ty = T[0] + (i0 - j0) * 24, T[1] + (i0 + j0) * 12
        up_a = (tx, ty - hp); up_b = (tx + wi * 24, ty + wi * 12 - hp)
        b = (tx + wi * 24, ty + wi * 12); c = (tx + (wi - hj) * 24, ty + (wi + hj) * 12); d = (tx - hj * 24, ty + hj * 12)
        up_d = (d[0], d[1] - hp)
        pts = [up_a, up_b, b, c, d, up_d]            # convex hexagon = silhouette of the prism, clockwise on screen
        ok = np.ones(M.shape, bool)
        for k in range(6):
            ax, ay = pts[k]; bx, by = pts[(k + 1) % 6]
            ok &= (bx - ax) * (py - ay) - (by - ay) * (px - ax) >= -1e-9
        return ok

    def iou(s):
        inter = float((s & M).sum())
        return inter / (float(s.sum()) + msum - inter + 1e-9)

    art_hp = int(round(art_h * LEVEL_H))
    iou_art = iou(silhouette(0, 0, fw, fh, art_hp))
    best = None
    for i0 in range(fw):
        for i1 in range(i0 + 1, fw + 1):
            for j0 in range(fh):
                for j1 in range(j0 + 1, fh + 1):
                    for hp in (range(6, hmax + 1, 2) if fit_height else [art_hp]):
                        sc = iou(silhouette(i0, j0, i1 - i0, j1 - j0, hp))
                        sc += 0.004 * (i1 - i0) * (j1 - j0) - 0.0004 * abs(hp - art_hp)      # tie-breaks: bigger box, art height
                        if best is None or sc > best[0]:
                            best = (sc, i0, j0, i1 - i0, j1 - j0, hp)
    _, i0, j0, wi, hj, hp = best
    return i0, j0, wi, hj, hp, iou(silhouette(i0, j0, wi, hj, hp)), iou_art


def stage1_box(shape, T, fw, fh, hpx, i0=0, j0=0):
    """Label image from the proxy box alone (0 outside the box silhouette)."""
    lab = np.zeros(shape, np.uint8)
    polys = box_polys(T, fw, fh, hpx, i0, j0)
    for face in (RIGHT, LEFT, ROOF):          # roof painted last: wins the shared ridge pixels
        lab[poly_mask(shape, polys[face])] = face
    return lab


# ------------------------------------------------------------------ stage 2 helpers
def shift(a, dy, dx, fill=0):
    out = np.full_like(a, fill)
    H, W = a.shape[:2]
    ys, yd = (slice(max(dy, 0), H + min(dy, 0)), slice(max(-dy, 0), H + min(-dy, 0)))
    xs, xd = (slice(max(dx, 0), W + min(dx, 0)), slice(max(-dx, 0), W + min(-dx, 0)))
    out[ys, xs] = a[yd, xd]
    return out


def median3(a, valid):
    """3x3 median over valid pixels only (invalid -> nan ignored)."""
    st = np.stack([shift(np.where(valid, a, np.nan), dy, dx, np.nan) for dy in (-1, 0, 1) for dx in (-1, 0, 1)])
    with np.errstate(all='ignore'):
        import warnings
        with warnings.catch_warnings():
            warnings.simplefilter('ignore')
            m = np.nanmedian(st, axis=0)
    return m


def erode_depth(mask_by_label, maxd=4):
    """How many 4-neighbour erosion steps a pixel survives inside its own box face (0..maxd)."""
    depth = np.zeros(mask_by_label.shape, np.int32)
    cur = mask_by_label > 0
    lab = mask_by_label
    for d in range(1, maxd + 1):
        ok = cur.copy()
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            ok &= shift(lab, dy, dx, 0) == lab
        depth[ok] = d
        cur = ok
        if not ok.any():
            break
    return depth


def luminance(rgb):
    return 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]


def in_ranges(idx, ranges):
    m = np.zeros(idx.shape, bool)
    for a, b in ranges:
        m |= (idx >= a) & (idx <= b)
    return m


class Hist:
    """Smoothed 1-D brightness histogram per face -> -log density cost."""
    def __init__(self, nb=32):
        self.nb = nb

    def fit(self, L, lab, weight):
        self.p = {}
        for c in (ROOF, LEFT, RIGHT):
            sel = lab == c
            h = np.bincount(np.clip((L[sel] / 256 * self.nb).astype(int), 0, self.nb - 1), weights=weight[sel], minlength=self.nb).astype(float)
            h = np.convolve(np.pad(h, 2, mode='edge'), [1, 2, 3, 2, 1], 'valid') / 9.0     # smooth
            h += 0.4                                                                      # floor (never absolute)
            self.p[c] = h / h.sum()

    def cost(self, L, c):
        b = np.clip((L / 256 * self.nb).astype(int), 0, self.nb - 1)
        return -np.log(self.p[c][b]) + np.log(1.0 / self.nb)       # 0 for a flat density


def stage2_refine(idx, rgb, box, opaque, params=None):
    """Refine/extend the box labels inside opaque pixels. Returns final label image + debugging info."""
    P = dict(wb=1.0, wp=2.6, beta=0.8, iters=14, rounds=3, contrast=22.0)
    if params:
        P.update(params)
    H, W = idx.shape
    L = luminance(rgb.astype(float))
    known = opaque & ~in_ranges(idx, IGNORE_RANGES)           # trustworthy brightness: not house colour, not light/glow
    Ls = np.where(known, L, 0.0)
    Lm = median3(L, known)
    Lm = np.where(known & np.isfinite(Lm), Lm, 0.0)
    known &= np.isfinite(median3(L, known))

    boxlab = np.where(opaque, box, 0)
    depth = erode_depth(boxlab, 4)
    conf = np.where(boxlab > 0, 0.35 + 0.65 * depth / 4.0, 0.0)

    # contrast-sensitive neighbour weights (8-neighbourhood)
    dirs = [(0, 1, 1.0), (1, 0, 1.0), (1, 1, 0.7), (1, -1, 0.7)]
    nbw = []
    for dy, dx, w0 in dirs:
        sh = shift(Lm, dy, dx)
        both = opaque & shift(opaque, dy, dx, False)
        k2 = known & shift(known, dy, dx, False)
        c = np.where(k2, np.exp(-((Lm - sh) / P['contrast']) ** 2), 0.55)      # unknown brightness -> medium coupling
        nbw.append((dy, dx, np.where(both, w0 * c, 0.0)))

    lab = np.where(boxlab > 0, boxlab, 0)
    # unlabelled opaque pixels start from the brightest-matching class using the first histogram
    hist = Hist()
    for rnd in range(P['rounds']):
        wt = np.where(lab > 0, np.where(boxlab == lab, 0.3 + conf, 0.35), 0.0) * known
        if rnd == 0:
            wt = conf * known * (boxlab > 0)
        hist.fit(Lm, np.where(wt > 0, lab if rnd else boxlab, 0), wt)
        U = np.zeros((4, H, W))
        for c in (ROOF, LEFT, RIGHT):
            u = np.where(known, P['wb'] * hist.cost(Lm, c), 0.0)
            u = u + np.where(boxlab > 0, P['wp'] * conf * (boxlab != c), 0.0)
            U[c] = u
        cur = np.where(opaque, np.where(lab > 0, lab, 1 + np.argmin(U[1:], 0)), 0)
        par = (np.add.outer(np.arange(H), np.arange(W)) & 1)
        for it in range(P['iters']):
            cost = U[1:].copy()
            for c in (ROOF, LEFT, RIGHT):
                pen = np.zeros((H, W))
                for dy, dx, w in nbw:
                    pen += w * (shift(cur, dy, dx) != c) * (shift(cur, dy, dx) != 0)
                    pen += shift(w, -dy, -dx) * (shift(cur, -dy, -dx) != c) * (shift(cur, -dy, -dx) != 0)
                cost[c - 1] = cost[c - 1] + P['beta'] * 2.2 * pen
            new = 1 + np.argmin(cost, 0)
            upd = opaque & (par == (it & 1))
            cur = np.where(upd, new, cur)
        lab = np.where(opaque, cur, 0)
    # speckle clean-up: a pixel whose own label has <=2 of its 8 neighbours but another label has >=5 takes the majority
    for _ in range(2):
        cnt = np.zeros((4, H, W), np.int32)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy or dx:
                    s = shift(lab, dy, dx)
                    for c in (1, 2, 3):
                        cnt[c] += (s == c)
        maj = np.argmax(cnt[1:], 0) + 1
        own = np.take_along_axis(cnt, lab[None].astype(np.int64), 0)[0]
        flip = opaque & (own <= 2) & (np.max(cnt[1:], 0) >= 5)
        lab = np.where(flip, maj, lab)
    lab = clean_components(lab, opaque, P.get('minsize', 28))
    return lab.astype(np.uint8), dict(known=known, L=Lm, conf=conf, hist=hist)


def clean_components(lab, opaque, minsize):
    """Re-label 4-connected same-label islands smaller than minsize with the most common label around them."""
    from collections import deque, Counter
    H, W = lab.shape
    lab = lab.copy()
    for _ in range(3):
        seen = np.zeros((H, W), bool)
        changed = False
        for y0, x0 in zip(*np.where(opaque)):
            if seen[y0, x0]:
                continue
            c = lab[y0, x0]
            comp, q, ring = [], deque([(y0, x0)]), Counter()
            seen[y0, x0] = True
            while q:
                y, x = q.popleft()
                comp.append((y, x))
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        yy, xx = y + dy, x + dx
                        if (dy or dx) and 0 <= yy < H and 0 <= xx < W and opaque[yy, xx]:
                            if lab[yy, xx] == c:
                                if (dy == 0 or dx == 0) and not seen[yy, xx]:
                                    seen[yy, xx] = True
                                    q.append((yy, xx))
                            else:
                                ring[lab[yy, xx]] += 1
            if len(comp) < minsize and ring:
                new = ring.most_common(1)[0][0]
                for y, x in comp:
                    lab[y, x] = new
                changed = True
        if not changed:
            break
    return lab


# ------------------------------------------------------------------ rendering
def team_rgb(idx, pal, gdi):
    """Colour pixels through the palette; house-colour ramp (16-31) recoloured to a team colour (GDI gold / Nod red)."""
    rgb = pal[idx].astype(float)
    ramp = in_ranges(idx, [REMAP])
    if gdi:
        f = pal[idx][..., 0].astype(float) / 255.0
        rgb[ramp] = (np.stack([f * 250, f * 200, f * 20], -1))[ramp]
    return np.clip(rgb, 0, 255)


def label_img(lab, opaque=None, outside=None, bg=COL[0]):
    out = np.zeros(lab.shape + (3,), np.uint8)
    out[:] = bg
    for c in (1, 2, 3):
        out[lab == c] = COL[c]
    if outside is not None:
        out[outside] = GREY_OUT
    return out


def lit(rgb, lab, opaque, emissive, direction, elev=38.0, wrap=0.5, amb=0.30, gain=1.25):
    """Wrap lighting through the face map. Screen-left light = world (-X,+Y); world +X faces SE (right wall), +Y faces SW (left wall)."""
    e = np.radians(elev)
    sx, sy = {'left': (-1, 1), 'right': (1, -1)}[direction]
    n = np.hypot(sx, sy)
    Lv = np.array([sx / n * np.cos(e), sy / n * np.cos(e), np.sin(e)])
    normals = {ROOF: np.array([0, 0, 1.0]), LEFT: np.array([0, 1.0, 0]), RIGHT: np.array([1.0, 0, 0])}
    fac = np.ones(lab.shape)
    for c, nv in normals.items():
        d = float(nv @ Lv)
        l = np.clip((d + wrap) / (1 + wrap), 0, 1)
        l = l * l * (3 - 2 * l)                       # smooth shoulder
        fac[lab == c] = amb + (1 - amb) * l * gain
    fac = np.where(emissive, 1.0, fac)
    out = rgb * fac[..., None]
    tint = np.array([1.04, 1.0, 0.94]) if direction == 'left' else np.array([0.95, 1.0, 1.05])   # faint warm / cool key
    out = np.where(emissive[..., None], rgb, out * tint)
    return np.clip(out, 0, 255)


def process(name, rules, art, pal, theater='temperate', frame=0, override=None, fit=False):
    fn, (fw, fh), height, remap, graphic = resolve_building(name, rules, art, theater)
    if override:
        fn = override.get('shp', fn); fw, fh = override.get('foundation', (fw, fh)); height = override.get('height', height)
    path = fn if os.path.isabs(fn) else os.path.join(RAW, fn)
    data = open(path, 'rb').read()
    W, H, n, (fx, fy, w, h, pix) = read_shp(data, frame)

    # working canvas = SHP canvas plus PAD on every side. Engine anchor: sprite canvas centre sits on the footprint's top vertex.
    SH = (H + 2 * PAD, W + 2 * PAD)
    idx = np.zeros(SH, np.uint8)
    idx[PAD + fy:PAD + fy + h, PAD + fx:PAD + fx + w] = pix
    opaque = idx != 0
    T = (PAD + W // 2, PAD + H // 2)
    hpx = int(round(height * LEVEL_H))
    box_art = stage1_box(SH, T, fw, fh, hpx)                       # the plain foundation x art Height box
    fitinfo = None
    if fit:
        i0, j0, wi, hj, hp, iou, iou_art = fit_box(opaque, T, fw, fh, height)
        fitinfo = dict(i0=i0, j0=j0, wi=wi, hj=hj, hpx=hp, iou=iou, iou_art=iou_art)
        box = stage1_box(SH, T, wi, hj, hp, i0, j0)
    else:
        box = box_art
    rgb = team_rgb(idx, pal, gdi=graphic[0] == 'G')
    final, dbg = stage2_refine(idx, rgb, box, opaque)
    return dict(name=name, shp=fn, foundation=(fw, fh), height=height, hpx=hpx, frames=n, W=W, H=H, T=T, idx=idx, opaque=opaque,
                rgb=rgb, box=box, box_art=box_art, fit=fitinfo, final=final, dbg=dbg, ign=in_ranges(idx, IGNORE_RANGES) & opaque)


def crop_box(r, margin=6):
    """Union of sprite and box silhouette, with margin."""
    m = r['opaque'] | (r['box'] > 0)
    ys, xs = np.where(m)
    return max(ys.min() - margin, 0), ys.max() + margin + 1, max(xs.min() - margin, 0), xs.max() + margin + 1


def up(a, s):
    return np.repeat(np.repeat(a, s, 0), s, 1)


def make_sample(r, scale=3):
    y0, y1, x0, x1 = crop_box(r)
    sl = (slice(y0, y1), slice(x0, x1))
    bg = np.array(COL[0], float)
    op = r['opaque'][sl]
    orig = np.where(op[..., None], r['rgb'][sl], bg)
    # stage 1 panel: box faces everywhere inside the box; sprite pixels outside the box silhouette in grey
    box = r['box'][sl]
    s1 = label_img(box, outside=op & (box == 0))
    # (dim the box faces where there is no sprite so the sprite stays readable)
    s1 = np.where(((box > 0) & ~op)[..., None], (s1 * 0.35 + 8).astype(np.uint8), s1)
    fin = label_img(np.where(op, r['final'][sl], 0))
    lt = []
    for d in ('left', 'right'):
        lm = lit(r['rgb'], r['final'], r['opaque'], r['ign'], d)[sl]
        lt.append(np.where(op[..., None], lm, bg))
    panels = [orig, s1, fin] + lt
    panels = [up(np.asarray(p).astype(np.uint8), scale) for p in panels]
    minw = 100 * scale                                   # keep captions readable on small sprites
    def padw(p):
        if p.shape[1] >= minw:
            return p
        a = (minw - p.shape[1]) // 2
        out = np.empty((p.shape[0], minw, 3), np.uint8); out[:] = COL[0]
        out[:, a:a + p.shape[1]] = p
        return out
    panels = [padw(p) for p in panels]
    gap = np.full((panels[0].shape[0], 6 * scale // 3, 3), 50, np.uint8)
    row = []
    for i, p in enumerate(panels):
        row += [p] + ([gap] if i < len(panels) - 1 else [])
    img = np.concatenate(row, 1)
    # caption bar
    cap = Image.new('RGB', (img.shape[1], 30), (10, 10, 14))
    dr = ImageDraw.Draw(cap)
    pw = panels[0].shape[1] + gap.shape[1]
    ch = r['final'][sl][op]
    share = [(ch == c).mean() * 100 for c in (1, 2, 3)]
    chg = ((r['final'][sl] != box)[op]).mean() * 100
    f = r['fit']
    dr.text((3, 3), '%s (%s)' % (r['name'], r['shp']), fill=(235, 235, 235))
    dr.text((3, 15), 'original, house colour recoloured', fill=(170, 170, 170))
    s1 = 'stage 1: proxy box (grey = sprite outside box)'
    s1b = 'foundation %dx%d, art Height %.1f = %dpx' % (*r['foundation'], r['height'], r['hpx'])
    if f:
        s1b += ' | fit x%d-%d y%d-%d IoU %.2f (plain %.2f)' % (f['i0'], f['i0'] + f['wi'], f['j0'], f['j0'] + f['hj'], f['iou'], f['iou_art'])
    dr.text((pw + 3, 3), s1, fill=(235, 235, 235))
    dr.text((pw + 3, 15), s1b, fill=(170, 170, 170))
    dr.text((2 * pw + 3, 3), 'stage 2: final roof/left/right', fill=(235, 235, 235))
    dr.text((2 * pw + 3, 15), '%.0f/%.0f/%.0f%% of pixels; %.0f%% differ from box' % (*share, chg), fill=(170, 170, 170))
    dr.text((3 * pw + 3, 3), 'lit from LEFT (via final map)', fill=(235, 235, 235))
    dr.text((4 * pw + 3, 3), 'lit from RIGHT (via final map)', fill=(235, 235, 235))
    return np.concatenate([np.asarray(cap), img], 0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('names', nargs='*')
    ap.add_argument('--out', default=os.path.join(HERE, 'samples'))
    ap.add_argument('--rules', default=os.path.join(GAME, 'rules.ini'))
    ap.add_argument('--art', default=os.path.join(GAME, 'art.ini'))
    ap.add_argument('--pal', default=os.path.join(RAW, 'UNITTEM.PAL'))
    ap.add_argument('--theater', default='temperate', choices=['temperate', 'snow'])
    ap.add_argument('--frame', type=int, default=0)
    ap.add_argument('--scale', type=int, default=3)
    ap.add_argument('--no-fit', action='store_true', help='use the plain foundation x art-Height box (no extent/height search)')
    ap.add_argument('--shp'); ap.add_argument('--foundation'); ap.add_argument('--height', type=float); ap.add_argument('--name')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    os.makedirs(os.path.join(a.out, 'labels'), exist_ok=True)
    rules, art = read_ini(a.rules), read_ini(a.art)
    pal = load_pal(a.pal)
    jobs = []
    if a.shp:
        fw, fh = map(int, a.foundation.lower().split('x'))
        jobs.append((a.name or os.path.basename(a.shp), dict(shp=a.shp, foundation=(fw, fh), height=a.height or 1.0)))
    else:
        jobs = [(n, None) for n in (a.names or DEFAULT_BUILDINGS)]
    sheets = []
    for name, ov in jobs:
        r = process(name.upper(), rules, art, pal, a.theater, a.frame, ov, fit=not a.no_fit)
        img = make_sample(r, a.scale)
        Image.fromarray(img).save(os.path.join(a.out, '%s.png' % r['name']))
        y0, y1, x0, x1 = crop_box(r)
        # machine-readable labels: canvas-sized (SHP W x H) 8-bit PNG, values 0..3, plus stage-1 only
        for tag, arr in (('final', r['final']), ('box', np.where(r['opaque'], r['box'], 0))):
            Image.fromarray(arr[PAD:PAD + r['H'], PAD:PAD + r['W']].astype(np.uint8)).save(os.path.join(a.out, 'labels', '%s_%s.png' % (r['name'], tag)))
        ch = (r['final'][r['opaque']] != r['box'][r['opaque']]).mean() * 100
        print('%-7s %-11s foundation %dx%d height %.1f (%dpx) sprite %dx%d  opaque %d  stage2 changed %.0f%% of pixels' %
              (r['name'], r['shp'], *r['foundation'], r['height'], r['hpx'], r['W'], r['H'], r['opaque'].sum(), ch))
        if r['fit']:
            f = r['fit']
            print('        fit: cells x%d..%d y%d..%d, height %dpx, silhouette IoU %.2f (plain art box %.2f)' %
                  (f['i0'], f['i0'] + f['wi'], f['j0'], f['j0'] + f['hj'], f['hpx'], f['iou'], f['iou_art']))
        sheets.append(img)
    if len(sheets) > 1:
        wmax = max(s.shape[1] for s in sheets)
        # contact sheet at half the sample size so it stays a manageable image
        tiles = []
        for s in sheets:
            im = Image.fromarray(s)
            if a.scale > 2:        # contact sheet = samples at 2x (resampled from 3x so the captions stay legible)
                im = im.resize((im.width * 2 // a.scale, im.height * 2 // a.scale), Image.LANCZOS)
            tiles.append(np.asarray(im))
        wmax = max(t.shape[1] for t in tiles)
        sheet = np.full((sum(t.shape[0] + 4 for t in tiles), wmax, 3), 10, np.uint8)
        y = 0
        for t in tiles:
            sheet[y:y + t.shape[0], :t.shape[1]] = t
            y += t.shape[0] + 4
        Image.fromarray(sheet).save(os.path.join(a.out, '_all.png'))
        print('contact sheet', sheet.shape[1], 'x', sheet.shape[0])


if __name__ == '__main__':
    main()
