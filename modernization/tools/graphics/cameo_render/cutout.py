"""cutout -- subject cut-out of an ORIGINAL 64x48 cameo by per-pixel backdrop subtraction (replaces origmask.subject_region).

The original studio set is one picture, but it comes in a few variants (checked by clustering the border pixels of all 97 cameos):
a mud-floor set (58 cameos), a green-grid set (super weapons, portraits), an infantry floor, a sky set, a radar-plug set and a few
singletons.  For each variant with >= 3 members the backdrop is estimated per pixel as the densest colour cluster over its members
(mode, refined by an EM pass that ignores pixels that currently look like subject).  Where the subject of most members covers the
pixel (the middle of the frame) the estimate is unreliable and the old colour classifier (origmask.raw_mask) decides instead.
Grid cameos use the exact grid palette (4 or 5 very dark colours), so solid green subject areas (the Chemical Missile body) survive.
Clean-up: remove components < 12 px, fill holes, close by 1 px.  Dark subject parts inside the outline stay with the subject
(hole fill); a black wall that touches the frame border is background by construction, so no black slab is left.
Cached in full_set\\_src\\bgcache.npz.
"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cameolib as cl, origmask as om

CACHE = os.path.join(cl.OUT, '_src', 'bgcache.npz')
GRID_PAL = np.array([(4, 4, 4), (8, 8, 8), (8, 28, 8), (24, 56, 24), (8, 56, 8), (16, 40, 16), (12, 12, 12), (16, 16, 16)], np.float32)
_S = {}


def _all():
    if 'A' not in _S:
        _S['A'] = np.stack([np.array(cl.orig_cameo(c)) for c in cl.CAMEOS]).astype(np.float32)
    return _S['A']


def _border():
    reg = np.zeros((48, 64), bool); reg[:, :5] = 1; reg[:, -5:] = 1; reg[:9] = 1; reg[-4:] = 1
    return reg


def is_grid(a):
    d = np.abs(a[26:, :, None, :] - GRID_PAL[None, None, 2:6]).sum(3).min(2)      # the green lattice colours only
    return (d <= 8).mean() > 0.04


def _mode_bg(X, tol=30, iters=2, thr=90):
    n = len(X)
    bg = np.zeros(X.shape[1:], np.float32); sup = np.zeros(X.shape[1:3], np.float32)
    valid = np.ones(X.shape[:3], bool)
    for it in range(iters):
        for y in range(X.shape[1]):
            for x in range(X.shape[2]):
                ok = valid[:, y, x]
                if ok.sum() < 2:
                    ok = np.ones(n, bool)
                v = X[ok, y, x]
                d = np.abs(v[:, None] - v[None]).sum(2) < tol
                c = d.sum(1); i = c.argmax()
                bg[y, x] = v[d[i]].mean(0); sup[y, x] = c[i] / n
        valid = np.abs(X - bg[None]).sum(3) < thr
    return bg, sup


def build():
    A = _all()
    names = [c for c in cl.CAMEOS]
    reg = _border(); X = A[:, reg]
    n = len(X)
    D = np.zeros((n, n), np.float32)
    for i in range(n):
        D[i] = np.median(np.abs(X - X[i]).sum(2), axis=1)
    lab = -np.ones(n, int); k = 0
    for i in range(n):
        if lab[i] >= 0:
            continue
        m = (D[i] < 12) & (lab < 0); lab[m] = k; k += 1
    out = dict(lab=lab)
    for j in range(k):
        mem = np.nonzero(lab == j)[0]
        if len(mem) >= 3 and not all(is_grid(A[i]) for i in mem):
            bg, sup = _mode_bg(A[mem])
            out['bg%d' % j] = bg; out['sup%d' % j] = sup
    os.makedirs(os.path.dirname(CACHE), exist_ok=True)
    np.savez(CACHE, **out)


def _load():
    if 'C' not in _S:
        if not os.path.exists(CACHE):
            build()
        _S['C'] = dict(np.load(CACHE))
    return _S['C']


def backdrop_for(cam):
    """(bg 48x64x3, support 48x64) of the variant this cameo belongs to (nearest variant for singletons)."""
    C = _load(); i = cl.CAMEOS.index(cam); lab = C['lab'][i]
    keys = [k for k in C if k.startswith('bg') and (C['lab'] == int(k[2:])).sum() >= 8]
    if 'bg%d' % lab not in C or (C['lab'] == lab).sum() < 8:
        A = _all()[i]; reg = _border()
        best = min(keys, key=lambda k: np.median(np.abs(A[reg] - C[k][reg]).sum(1)))
        lab = int(best[2:])
    return C['bg%d' % lab], C['sup%d' % lab]


def _comps(m):
    return om._components(m)


def _dil(m, it=1):
    return om._dil(m, it)


def _ero(m, it=1):
    return om._ero(m, it)


def cutout(cam, min_comp=12, close=1, peel=3):
    """returns (mask 48x64 bool, info dict)."""
    im = cl.orig_cameo(cam)
    a = np.array(im).astype(np.float32)
    h, w = a.shape[:2]
    rows = np.arange(h)[:, None] * np.ones((1, w))
    old_bg = ~om.raw_mask(im)
    rim = (rows < 9) & (om._rimdist(a) < 64)
    if is_grid(a):
        d = np.abs(a[:, :, None, :] - GRID_PAL[None, None]).sum(3).min(2)
        dgreen = (a[..., 1] >= a[..., 0] + 12) & (a[..., 1] >= a[..., 2] + 8) & (a[..., 1] <= 76) & (a[..., 0] <= 34) & (a[..., 2] <= 34)   # lattice greens not in the exact palette
        dgreen &= ~_dil(_ero(dgreen, 1), 1)          # ... but only thin lines: solid green areas (3 px or wider) are subject
        bgp = (d <= 8) | dgreen | rim | ((rows < 26) & (a.sum(2) < 90) & ((np.arange(w)[None, :] >= 0)))
        info = 'grid'
    else:
        bg, sup = backdrop_for(cam)
        d = np.abs(a - bg).sum(2)
        rel = sup >= 0.30
        bgp = np.where(rel, d <= 26, old_bg)
        bgp |= rim
        info = 'median'
    m = ~bgp
    m = _ero(_dil(m, 0 if False else 0), 0) if False else m
    # remove small components
    lab, sizes = _comps(m)
    keep = sizes >= min_comp; keep[0] = False
    m = keep[lab]
    # drop flat floor-strip slivers that lie on the bottom/side border and are tiny relative to the main subject
    lab, sizes = _comps(m)
    if len(sizes) > 1:
        big = sizes[1:].max()
        for i in range(1, len(sizes)):
            ys, xs = np.nonzero(lab == i)
            if sizes[i] < 0.25 * big and (ys.min() >= 36 or xs.max() <= 1 or xs.min() >= w - 2) and (ys.max() - ys.min()) <= 5:
                m[lab == i] = False
            elif sizes[i] < 0.2 * big and (xs.min() >= w - 3 or xs.max() <= 2 or ys.max() >= h - 1) and (xs.max() - xs.min()) <= 3:
                m[lab == i] = False          # lattice leftovers hugging the frame border
    m = _ero(_dil(m, close), close) if close > 1 else _ero(_dil(m, 1), 1)
    m = om.fill_holes(m)
    if peel and info != 'grid':
        # mud that clings to the lower boundary: brown, low-luma, low-saturation pixels peel off from the outside, a few passes
        r_, g_, b_ = a[..., 0], a[..., 1], a[..., 2]
        L = 0.299 * r_ + 0.587 * g_ + 0.114 * b_
        mx = a.max(2); sat = (mx - a.min(2)) / np.maximum(mx, 1)
        mud = (r_ >= g_ - 10) & (g_ >= b_ - 1) & (sat > 0.22) & (sat < 0.75) & (L < 104) & (b_ < 0.62 * r_ + 6) & (rows >= 26)
        for _ in range(peel):
            bnd = m & ~_ero(m, 1)
            m = m & ~(bnd & mud)
    # one more small-component pass and peel isolated 1-px spurs
    lab, sizes = _comps(m)
    keep = sizes >= min_comp; keep[0] = False
    m = keep[lab]
    return m, dict(kind=info)
