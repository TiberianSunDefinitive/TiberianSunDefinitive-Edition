"""origmask -- separate the subject of an ORIGINAL 64x48 cameo from its studio backdrop by colour (no AI, no templates).

The original studio is one set for every cameo: a grey rock rim (rows 0-8), a black wall (rows 8-26) and a brown mud floor
(rows 26-48), with a dark-green grid instead of the mud for the super weapon/infantry cameos.  The mask is built per pixel from
how far its colour is from what that region of the studio looks like:
  wall  : luma above the wall level (and not the grey rim)
  floor : brown, low-luma, mud-like colours are backdrop; saturated bright (gold), red, cyan, grey or white pixels are subject
  grid  : dark green lines/black are backdrop
then small specks are removed, holes filled and the result is closed.  Dark subject parts that look like shadow or wall (tyres,
undersides) are lost; separation_score() = share of the mask in the biggest blob, report() gives a plain quality note.
"""
import os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cameolib as cl


def _luma(a):
    return 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]


def _components(m):
    h, w = m.shape
    lab = np.zeros(m.shape, int); n = 0; sizes = [0]
    for y in range(h):
        for x in range(w):
            if m[y, x] and not lab[y, x]:
                n += 1; st = [(y, x)]; lab[y, x] = n; c = 0
                while st:
                    a, b = st.pop(); c += 1
                    for dy in (-1, 0, 1):
                        for dx in (-1, 0, 1):
                            yy, xx = a + dy, b + dx
                            if 0 <= yy < h and 0 <= xx < w and m[yy, xx] and not lab[yy, xx]:
                                lab[yy, xx] = n; st.append((yy, xx))
                sizes.append(c)
    return lab, np.array(sizes)


def _dil(m, it=1):
    for _ in range(it):
        p = np.pad(m, 1)
        m = p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:] | p[:-2, :-2] | p[2:, 2:] | p[:-2, 2:] | p[2:, :-2]
    return m


def _ero(m, it=1):
    return ~_dil(~m, it)


def fill_holes(m):
    h, w = m.shape
    out = ~m
    seen = np.zeros_like(m); st = [(y, x) for y in range(h) for x in (0, w - 1) if out[y, x]] + [(y, x) for x in range(w) for y in (0, h - 1) if out[y, x]]
    for p in st:
        seen[p] = True
    while st:
        y, x = st.pop()
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            yy, xx = y + dy, x + dx
            if 0 <= yy < h and 0 <= xx < w and out[yy, xx] and not seen[yy, xx]:
                seen[yy, xx] = True; st.append((yy, xx))
    return ~seen


_RIM = None


def rim_median():
    """per-pixel median of rows 0-13 over all 97 cameos: the stable grey rock rim of the original studio."""
    global _RIM
    if _RIM is None:
        A = np.stack([np.array(cl.orig_cameo(c)) for c in cl.CAMEOS]).astype(np.float32)
        _RIM = np.median(A[:, :13], axis=0)
    return _RIM


def _rimdist(a):
    d = np.full(a.shape[:2], 1e9, np.float32)
    d[:13] = np.abs(a[:13] - rim_median()).sum(2)
    return d


def raw_mask(im):
    a = np.array(im).astype(np.float32)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    L = _luma(a)
    h, w = L.shape
    rows = np.arange(h)[:, None] * np.ones((1, w))
    mx = a.max(2); mn = a.min(2)
    sat = (mx - mn) / np.maximum(mx, 1)
    mud = (r >= g - 10) & (g >= b - 1) & (sat > 0.25) & (sat < 0.97) & (L < np.where(rows >= 38, 120, 102)) & (r < np.where(rows >= 38, 165, 150)) & (b < 0.6 * r + 4)
    # green grid backdrop: dark, green-dominant
    grid = (g >= r) & (g >= b) & (L < 60) & (mx < 110)
    wallbg = (L < 30) & (sat < 0.55) & ~((r > g + 25) & (r > 60))
    rim = (rows < 13) & (np.abs(a - rim_median()[None]).sum(2)[0] < 64 if False else _rimdist(a) < 64)
    shadowish = (L < 18) | ((L < 34) & (rows >= 22))
    bg = mud | grid | wallbg | rim | shadowish
    # adaptive floor: colours that occur on this cameo's own left/right/bottom border strip (rows >= 28) and are connected to it
    key = (a[..., 0].astype(np.int64) << 16) | (a[..., 1].astype(np.int64) << 8) | a[..., 2].astype(np.int64)
    strip = np.zeros((h, w), bool); strip[28:, :2] = True; strip[28:, -2:] = True; strip[-2:, :] = True
    ks, kc = np.unique(key[strip], return_counts=True)
    pal = set(ks[kc >= 2].tolist())
    flo = np.isin(key, list(pal)) & (rows >= 28) & (sat < 0.30) & (L < 110)
    seen = np.zeros((h, w), bool)
    st = [(y, x) for (y, x) in zip(*np.nonzero(flo & strip))]
    for q in st:
        seen[q] = True
    while st:
        y, x = st.pop()
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            yy, xx = y + dy, x + dx
            if 0 <= yy < h and 0 <= xx < w and flo[yy, xx] and not seen[yy, xx]:
                seen[yy, xx] = True; st.append((yy, xx))
    bg = bg | seen
    return ~bg


def subject_mask(name_or_im, clean=True):
    im = cl.orig_cameo(name_or_im) if isinstance(name_or_im, str) else name_or_im
    m = raw_mask(im)
    if not clean:
        return m
    # keep the subject core (opened, components >= 12 percent of the largest) and whatever of the raw mask lies within 2 px of it
    op = _dil(_ero(m, 1), 1)
    lab, sizes = _components(op)
    if len(sizes) < 2:
        return m
    keep = sizes >= 0.12 * sizes[1:].max(); keep[0] = False
    core = keep[lab]
    m = m & _dil(core, 2)
    m = _ero(_dil(m, 1), 1)          # closing
    m = fill_holes(m)
    return m


def separation_score(m):
    lab, sizes = _components(m)
    if m.sum() == 0:
        return 0.0
    return float(sizes[1:].max() / m.sum())


def target_box(name_or_im):
    """robust bbox of the original's subject as (x0, y0, x1, y1) in 64x48 pixels (1st-99th percentile of the cleaned mask), or None."""
    m = subject_mask(name_or_im)
    m = _dil(_ero(m, 1), 1)                               # opening: drop thin floor leftovers
    lab, sizes = _components(m)
    if len(sizes) < 2:
        return None
    keep = np.nonzero(sizes[1:] >= 0.12 * sizes[1:].max())[0] + 1
    mm = np.isin(lab, keep)
    ys, xs = np.nonzero(mm)
    if len(xs) < 20:
        return None
    return (float(np.percentile(xs, 1)), float(np.percentile(ys, 1)), float(np.percentile(xs, 99)) + 1, float(np.percentile(ys, 99)) + 1)


def subject_region(name_or_im):
    """(region, core) bool masks at 64x48 for the 'original on new backdrop' alternative.
    core   = pixels that are clearly not backdrop colours (components >= 5 percent of the largest, flat floor strips dropped)
    region = core closed over gaps of up to ~4 px and hole-filled, so dark subject parts (tyres, black armour, the outline)
             that look like the old black wall are kept with the subject instead of being cut out."""
    im = cl.orig_cameo(name_or_im) if isinstance(name_or_im, str) else name_or_im
    m0 = raw_mask(im)
    h, w = m0.shape
    lab, sizes = _components(_dil(m0, 1))
    if len(sizes) < 2:
        return m0, m0
    keep = sizes >= max(8, 0.05 * sizes[1:].max()); keep[0] = False
    for i in range(1, len(sizes)):
        if keep[i]:
            ys, xs = np.nonzero(lab == i)
            small = sizes[i] < 0.5 * sizes[1:].max()
            if ys.max() - ys.min() <= 4 and (ys.max() >= h - 3 or xs.min() <= 1 or xs.max() >= w - 2) and small:
                keep[i] = False
            if i != int(np.argmax(sizes[1:])) + 1 and ys.min() >= 34 and ys.max() - ys.min() <= 11 and sizes[i] < 0.45 * sizes[1:].max():
                keep[i] = False         # a separate patch lying wholly on the floor strip: mud, not subject
    core = m0 & keep[lab]
    region = fill_holes(_ero(_dil(core, 3), 3))
    # peel the brown mud fringe that hangs on the subject's lower boundary (a few passes, floor zone only)
    a = np.array(im).astype(np.float32)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    L = _luma(a); mx = a.max(2); mn = a.min(2); sat = (mx - mn) / np.maximum(mx, 1)
    rows = np.arange(h)[:, None] * np.ones((1, w))
    loose = (r >= g - 10) & (g >= b - 1) & (sat > 0.30) & (L < 128) & (b < 0.55 * r + 4) & (rows >= 30)
    region = region & ~((L < 26) & ~_dil(core, 2))        # big black patches inside the hull are old wall, not subject
    gridlike = (g >= r - 4) & (g >= b - 4) & (L < 70) & (mx < 120) & (sat > 0.15)
    for _ in range(5):
        bnd = region & ~_ero(region, 1)
        region = region & ~(bnd & (loose | gridlike))
    region = fill_holes(region)
    return region, core
