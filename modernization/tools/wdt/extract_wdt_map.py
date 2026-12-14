#!/usr/bin/env python3
"""
Builds Shell\\WDTMAP_V2.TXT: georeferences the World Domination Tour click maps
(AMERCLICK1.PCX, EUROCLICK1.PCX + WDTMAP.INI) onto the v2 Earth globe
(Shell\\EARTHMAP.PNG, Shell\\EARTHVEC.BIN), exporting simplified, non-overlapping
lat/lon territory polygons and reticle centres for all 60 territories
(NorthAmerica 0..29, Europe 0..29) matching WDTRULES.INI.

Also renders modernization\\tools\\wdt\\wdtmap_v2_preview.png showing EARTHMAP.PNG
cropped to North America and Europe with territory outlines, reticle centres,
and territory index numbers for visual verification.

Usage:
    python -I extract_wdt_map.py [--game DIR] [--work DIR] [--out FILE] [--preview FILE]

Needs only Python stdlib + numpy + pillow (zero scipy/skimage/C++ dependencies).
"""
import argparse
import collections
import os
import struct
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

D = np.pi / 180.0

# Initial guesses (lat0, lon0, R_px, rot_deg, cx, cy) and search windows (lat, lon)
# for the two 640x400 WDT maps (note the right ~130px is reserved for TextRect/Logo).
CONTINENT_FIT_CONFIG = {
    'NorthAmerica': {
        'init': (38.0, -93.0, 620.0, 4.0, 245.0, 200.0),
        'lat_rng': (15.0, 60.0),
        'lon_rng': (-135.0, -55.0),
        'exclude_from_land': (),
    },
    'Europe': {
        'init': (50.0, 14.0, 620.0, 10.0, 260.0, 205.0),
        'lat_rng': (25.0, 75.0),
        'lon_rng': (-15.0, 50.0),
        # Territory 19 ("Black Sea") covers the Black Sea water itself; excluding it
        # from the land mask during fitting turns the Black Sea shore into a crisp
        # coastline landmark instead of pulling land onto water.
        'exclude_from_land': (19,),
    },
}

# Georeference of a click map from the last frame of its original tour movie (GDIAMERICA.VQA, frame 49), which draws
# the same territories pixel for pixel over a rendering of the real Earth: fit_movie_frame() parameters, as
# fit_projection() returns them. The click blob's outline fits the stylised coast well in the south-east and badly in
# the north-west, which slid the partition south-east (no Alberta or Saskatchewan, a wedge of Washington, Idaho and
# Montana in no territory). Europe keeps the outline fit: no independent measure shows its frame fit to be closer.
# Refit with --refit-movie NorthAmerica=<frame 49 as PNG>.
MOVIE_FIT = {
    'NorthAmerica': [40.97863044027515, -92.79002892830843, 627.5244329313315, 8.790061936389357, 254.91376741167903,
                     188.8332932790838, 0.06864859954927574, 0.06641992986603142, 0.07272464573063331],
}


def parse_ini(path):
    sections = collections.OrderedDict()
    cur = None
    with open(path, 'rb') as f:
        text = f.read().decode('latin-1')
    for raw in text.splitlines():
        line = raw.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('[') and ']' in line:
            cur = line[1:line.find(']')].strip()
            sections.setdefault(cur, collections.OrderedDict())
        elif cur is not None and '=' in line:
            k, v = line.split('=', 1)
            sections[cur][k.strip()] = v.strip()
    return sections


def resolve_work_file(work_dir, name):
    """Find <name> or WDT.MIX__<UPPER(name)> inside work_dir."""
    candidates = [
        name,
        name.upper(),
        'WDT.MIX__' + name,
        'WDT.MIX__' + name.upper(),
    ]
    for c in candidates:
        p = os.path.join(work_dir, c)
        if os.path.exists(p):
            return p
    # Case-insensitive fallback
    target_u = name.upper()
    for entry in os.listdir(work_dir):
        eu = entry.upper()
        if eu == target_u or eu == 'WDT.MIX__' + target_u:
            return os.path.join(work_dir, entry)
    raise FileNotFoundError(f'Could not find {name} in {work_dir}')


def read_earthvec_summary(vec_path):
    """Read Shell/EARTHVEC.BIN header & finest land ring count to verify dataset."""
    with open(vec_path, 'rb') as f:
        d = f.read()
    if d[:4] != b'EVEC':
        raise ValueError(f'{vec_path} is not a valid EVEC file')
    ver, n_levels = struct.unpack_from('<II', d, 4)
    p = 12 + 4 * n_levels
    layers, = struct.unpack_from('<I', d, p)
    p += 4
    kind, ink, _ = struct.unpack_from('<BBH', d, p)
    p += 4
    ring_count, = struct.unpack_from('<I', d, p)
    return ver, n_levels, layers, ring_count


def inverse_ortho(params, x, y):
    """Image pixel (x, y) -> (lat, lon, valid) via orthographic + small affine."""
    lat0, lon0, R, rot, cx, cy = params[:6]
    e2, e3, e4 = (list(params[6:9]) + [0.0, 0.0, 0.0])[:3]
    t = rot * D
    dx0 = x - cx
    dy0 = y - cy
    dx = dx0 + dy0 * e2
    dy = dx0 * e3 + dy0 * (1.0 + e4)
    u = (dx * np.cos(t) + dy * np.sin(t)) / R
    v = -(-dx * np.sin(t) + dy * np.cos(t)) / R
    rho = np.sqrt(u * u + v * v)
    ok = rho < 0.999
    c = np.arcsin(np.clip(rho, 0.0, 0.999))
    p0 = lat0 * D
    sin_lat = np.cos(c) * np.sin(p0) + np.where(
        rho > 1e-9, v * np.sin(c) * np.cos(p0) / np.maximum(rho, 1e-9), 0.0
    )
    lat = np.arcsin(np.clip(sin_lat, -1.0, 1.0))
    lon = lon0 * D + np.arctan2(
        u * np.sin(c), rho * np.cos(c) * np.cos(p0) - v * np.sin(c) * np.sin(p0)
    )
    return lat / D, (lon / D + 180.0) % 360.0 - 180.0, ok


def forward_ortho(params, lat, lon):
    """(lat, lon) -> (X, Y, front) via orthographic + inverse small affine."""
    lat0, lon0, R, rot, cx, cy = params[:6]
    p, l, p0, l0 = lat * D, lon * D, lat0 * D, lon0 * D
    u = np.cos(p) * np.sin(l - l0)
    v = np.cos(p0) * np.sin(p) - np.sin(p0) * np.cos(p) * np.cos(l - l0)
    front = np.sin(p0) * np.sin(p) + np.cos(p0) * np.cos(p) * np.cos(l - l0) > 0
    t = rot * D
    X = cx + (u * np.cos(t) - (-v) * np.sin(t)) * R
    Y = cy + (u * np.sin(t) + (-v) * np.cos(t)) * R
    if len(params) >= 9:
        e2, e3, e4 = params[6:9]
        a, b, c_, d = 1.0, e2, e3, 1.0 + e4
        det = a * d - b * c_
        dx, dy = X - cx, Y - cy
        X = cx + (d * dx - b * dy) / det
        Y = cy + (-c_ * dx + a * dy) / det
    return X, Y, front


def distance_transform_chamfer(mask, max_iter=40):
    """Pure-numpy 8-connected chamfer (1, sqrt(2)) distance transform."""
    inf = np.float32(1e6)
    dist = np.where(mask, np.float32(0.0), inf)
    s2 = np.float32(1.41421356)
    for _ in range(max_iter):
        p = np.pad(dist, 1, mode='constant', constant_values=inf)
        d = np.minimum(dist, p[:-2, 1:-1] + 1.0)
        d = np.minimum(d, p[2:, 1:-1] + 1.0)
        d = np.minimum(d, p[1:-1, :-2] + 1.0)
        d = np.minimum(d, p[1:-1, 2:] + 1.0)
        d = np.minimum(d, p[:-2, :-2] + s2)
        d = np.minimum(d, p[:-2, 2:] + s2)
        d = np.minimum(d, p[2:, :-2] + s2)
        d = np.minimum(d, p[2:, 2:] + s2)
        if np.array_equal(d, dist):
            break
        dist = d
    return dist


def nelder_mead(fn, x0, scales, maxiter=900):
    """Pure-numpy Nelder-Mead simplex optimizer."""
    n = len(x0)
    simplex = [x0.copy()]
    for i in range(n):
        v = x0.copy()
        v[i] += scales[i]
        simplex.append(v)
    fvals = [fn(v) for v in simplex]
    for _ in range(maxiter):
        order = np.argsort(fvals)
        simplex = [simplex[i] for i in order]
        fvals = [fvals[i] for i in order]
        if np.max(np.abs(np.array(simplex[1:]) - simplex[0]) / (scales + 1e-12)) < 1e-3:
            break
        centroid = np.mean(simplex[:-1], axis=0)
        xr = centroid + (centroid - simplex[-1])
        fr = fn(xr)
        if fvals[0] <= fr < fvals[-2]:
            simplex[-1], fvals[-1] = xr, fr
            continue
        if fr < fvals[0]:
            xe = centroid + 2.0 * (xr - centroid)
            fe = fn(xe)
            if fe < fr:
                simplex[-1], fvals[-1] = xe, fe
            else:
                simplex[-1], fvals[-1] = xr, fr
            continue
        if fr < fvals[-1]:
            xc = centroid + 0.5 * (xr - centroid)
            fc = fn(xc)
            if fc <= fr:
                simplex[-1], fvals[-1] = xc, fc
                continue
        else:
            xc = centroid + 0.5 * (simplex[-1] - centroid)
            fc = fn(xc)
            if fc < fvals[-1]:
                simplex[-1], fvals[-1] = xc, fc
                continue
        for i in range(1, n + 1):
            simplex[i] = simplex[0] + 0.5 * (simplex[i] - simplex[0])
            fvals[i] = fn(simplex[i])
    return simplex[0], fvals[0]


def derive_color_mapping(raw_click, wmap, continent):
    """
    Derive and verify click-map colour -> territory index (0..29) from WDTMAP.INI.

    In WDT.MIX, [NorthAmerica]/[Europe] declare Territory00..29=<Continent><idx>,
    and each section has Target=x,y. Sampling raw_click[y, x] directly yields
    pixel value == index for 59/60 territories (Europe15 'Alps' Target=(246,213)
    sits 2px north of pixel 15 at (246,215) due to concave shape).
    """
    mapping = {}
    notes = []
    for idx in range(30):
        sec_key = f'Territory{idx:02d}'
        sec_name = wmap[continent][sec_key]
        tx, ty = map(int, wmap[sec_name]['Target'].split(','))
        val = int(raw_click[ty, tx])
        if val == idx:
            mapping[val] = idx
        else:
            # Find nearest pixel of index idx to verify proximity
            ys, xs = np.nonzero(raw_click == idx)
            d2 = (xs - tx) ** 2 + (ys - ty) ** 2
            k = int(np.argmin(d2))
            dist = float(np.sqrt(d2[k]))
            mapping[idx] = idx
            notes.append(
                f'{sec_name} ({wmap[sec_name]["Name"]}): Target=({tx},{ty}) '
                f'hit pixel {val}, nearest pixel {idx} is {dist:.1f}px away at ({xs[k]},{ys[k]})'
            )
    assert len(mapping) == 30 and set(mapping.keys()) == set(range(30))
    return mapping, notes


def clean_clickmap(raw_click):
    """
    Replace stray invalid colour values (e.g. pixel value 198 in EUROCLICK1.PCX)
    and isolated <10px specks with majority 4-neighbour label (or 255).
    """
    out = raw_click.copy()
    H, W = out.shape
    bad_y, bad_x = np.nonzero((out >= 30) & (out != 255))
    removed_vals = []
    for y, x in zip(bad_y.tolist(), bad_x.tolist()):
        removed_vals.append((int(out[y, x]), x, y))
        nbs = []
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            ny, nx = y + dy, x + dx
            if 0 <= ny < H and 0 <= nx < W:
                v = int(out[ny, nx])
                if v < 30 or v == 255:
                    nbs.append(v)
        out[y, x] = collections.Counter(nbs).most_common(1)[0][0] if nbs else 255

    specks = 0
    for t in range(30):
        ys, xs = np.nonzero(out == t)
        pts = set(zip(ys.tolist(), xs.tolist()))
        while pts:
            sy, sx = pts.pop()
            q = [(sy, sx)]
            comp = [(sy, sx)]
            while q:
                y, x = q.pop()
                for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    nb = (y + dy, x + dx)
                    if nb in pts:
                        pts.remove(nb)
                        q.append(nb)
                        comp.append(nb)
            if len(comp) < 10:
                specks += len(comp)
                comp_set = set(comp)
                nbs = []
                for y, x in comp:
                    for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                        ny, nx = y + dy, x + dx
                        if 0 <= ny < H and 0 <= nx < W and (ny, nx) not in comp_set:
                            nbs.append(int(out[ny, nx]))
                fill = collections.Counter(nbs).most_common(1)[0][0] if nbs else 255
                for y, x in comp:
                    out[y, x] = fill
    return out, removed_vals, specks


def fit_projection(click_clean, earth_land, e_edge, clat, clon, cfg):
    """Fit orthographic + 3-param affine projection of click-map onto EARTHMAP.PNG."""
    land = click_clean < 30
    for eid in cfg['exclude_from_land']:
        land &= click_clean != eid
    lp = np.pad(land, 1, mode='constant', constant_values=False)
    l_erode = lp[:-2, 1:-1] & lp[2:, 1:-1] & lp[1:-1, :-2] & lp[1:-1, 2:] & land
    l_edge = land & ~l_erode
    dt_edge = np.minimum(distance_transform_chamfer(l_edge, 30), 25.0)
    dt_land = distance_transform_chamfer(land, 25)

    ey, ex = np.nonzero(l_edge)
    ey_f, ex_f = ey.astype(float), ex.astype(float)
    iys, ixs = np.nonzero(land)
    iys_f, ixs_f = iys[::13].astype(float), ixs[::13].astype(float)

    H_earth, W_earth = earth_land.shape
    H2, W2 = e_edge.shape
    lat_rng = cfg['lat_rng']
    lon_rng = cfg['lon_rng']

    r0 = max(0, int((90.0 - lat_rng[1]) / 180.0 * H2))
    r1 = min(H2, int((90.0 - lat_rng[0]) / 180.0 * H2) + 1)
    c0 = max(0, int((lon_rng[0] + 180.0) / 360.0 * W2))
    c1 = min(W2, int((lon_rng[1] + 180.0) / 360.0 * W2) + 1)
    dt_e_crop = np.minimum(distance_transform_chamfer(e_edge[r0:r1, c0:c1], 45), 40.0)
    deg_per_px = 180.0 / H2

    sel = (
        (clat >= lat_rng[0]) & (clat <= lat_rng[1])
        & (clon >= lon_rng[0]) & (clon <= lon_rng[1])
    )
    slat, slon = clat[sel][::2], clon[sel][::2]

    def sample_earth(lat, lon):
        x = ((lon + 180.0) / 360.0 * W_earth).astype(int) % W_earth
        y = np.clip(((90.0 - lat) / 180.0 * H_earth).astype(int), 0, H_earth - 1)
        return earth_land[y, x]

    def obj(p):
        if p[2] < 200.0 or p[2] > 2000.0:
            return 1e6
        lat, lon, ok = inverse_ortho(p, ixs_f, iys_f)
        in_land = np.where(ok, sample_earth(lat, lon), False)
        miss_land = 1.0 - float(np.mean(in_land))

        X, Y, front = forward_ortho(p, slat, slon)
        xi, yi = np.round(X).astype(int), np.round(Y).astype(int)
        ok_px = front & (xi >= 0) & (xi < 640) & (yi >= 0) & (yi < 400)
        if ok_px.sum() < 80:
            return 100.0
        xi, yi = xi[ok_px], yi[ok_px]
        near = dt_land[yi, xi] < 18.0
        if near.sum() < 50:
            return 100.0
        fwd_err = float(np.mean(dt_edge[yi[near], xi[near]]))

        elat, elon, eok = inverse_ortho(p, ex_f, ey_f)
        er = np.clip(((90.0 - elat) / 180.0 * H2).astype(int) - r0, 0, r1 - r0 - 1)
        ec = np.clip(((elon + 180.0) / 360.0 * W2).astype(int) - c0, 0, c1 - c0 - 1)
        d_deg = np.where(eok, dt_e_crop[er, ec] * deg_per_px, 10.0)
        # Keep closest 65% of perimeter pixels: ~30-35% of perimeter is inland border
        d_px = np.sort(d_deg) * (p[2] * D)
        rev_err = float(np.mean(d_px[:int(len(d_px) * 0.65)]))

        pen = 20.0 * float(np.sum(np.square(p[6:9]))) if len(p) >= 9 else 0.0
        return miss_land * 10.0 + fwd_err + rev_err + pen

    lat0, lon0, R0, rot0, cx0, cy0 = cfg['init']
    cands = []
    for dlat in (-6.0, 0.0, 6.0):
        for dlon in (-10.0, 0.0, 10.0):
            for rk in (0.85, 1.0, 1.18):
                for rot in (-10.0, 0.0, 10.0, 20.0):
                    for dcx in (-30.0, 0.0, 30.0):
                        for dcy in (-30.0, 0.0, 30.0):
                            p = np.array(
                                [lat0 + dlat, lon0 + dlon, R0 * rk, rot, cx0 + dcx, cy0 + dcy, 0.0, 0.0, 0.0],
                                dtype=float,
                            )
                            cands.append((obj(p), p))
    cands.sort(key=lambda c: c[0])

    best = (1e9, None)
    scales6 = np.array([4.0, 6.0, 60.0, 6.0, 25.0, 25.0])
    for _, p_start in cands[:4]:
        p6, v6 = nelder_mead(lambda q: obj(np.concatenate([q, [0.0, 0.0, 0.0]])), p_start[:6], scales6, maxiter=500)
        if v6 < best[0]:
            best = (v6, np.concatenate([p6, [0.0, 0.0, 0.0]]))

    scales9 = np.array([2.0, 3.0, 30.0, 3.0, 12.0, 12.0, 0.03, 0.03, 0.03])
    p9, v9 = nelder_mead(obj, best[1], scales9, maxiter=900)
    if v9 < best[0]:
        best = (v9, p9)
    p = best[1]

    elat, elon, _ = inverse_ortho(p, ex_f, ey_f)
    er = np.clip(((90.0 - elat) / 180.0 * H2).astype(int) - r0, 0, r1 - r0 - 1)
    ec = np.clip(((elon + 180.0) / 360.0 * W2).astype(int) - c0, 0, c1 - c0 - 1)
    d_px = np.sort(dt_e_crop[er, ec] * deg_per_px * (p[2] * D))
    coast = d_px[:int(len(d_px) * 0.65)]
    km_px = 6371.0 / p[2]
    med_km = float(np.median(coast)) * km_px
    p80_km = float(np.percentile(coast, 80)) * km_px
    return p, med_km, p80_km


def fit_movie_frame(frame_png, start, earth_land, log=print):
    """Fits the orthographic + affine parameters to a tour movie frame: its sea (blue above red) against the land of
    EARTHMAP.PNG, leaving out the green territory outlines, the thin graticule lines and the panel (x >= 496).
    Nelder-Mead on the share of mismatched pixels, started from 'start' (the click-blob fit)."""
    He, We = earth_land.shape
    f = np.asarray(Image.open(frame_png).convert('RGB')).astype(int)
    r, g, b = f[..., 0], f[..., 1], f[..., 2]
    sea = b > r + 3
    valid = np.ones(sea.shape, bool)
    valid[:, 496:] = False
    valid &= ~((g > 200) & (r < 80) & (b < 80))
    lp = np.pad(~sea, 2, constant_values=False)
    valid &= ~(sea & ((lp[2:-2, :-4] & lp[2:-2, 4:]) | (lp[:-4, 2:-2] & lp[4:, 2:-2])))
    ys, xs = np.nonzero(valid)
    xs_f, ys_f = xs + 0.5, ys + 0.5
    target_land = ~sea[ys, xs]

    def obj(p):
        lat, lon, ok = inverse_ortho(p, xs_f, ys_f)
        x = ((lon + 180.0) / 360.0 * We).astype(int) % We
        y = np.clip(((90.0 - lat) / 180.0 * He).astype(int), 0, He - 1)
        return float(np.mean(np.where(ok, earth_land[y, x], False) != target_land))

    start = np.asarray(start, dtype=float)
    best = (obj(start), start.copy())
    log(f'  frame fit: mismatch {best[0]:.4f} with the start parameters')
    scales6 = np.array([2.0, 3.0, 30.0, 3.0, 12.0, 12.0])
    for _ in range(3):
        p6, v6 = nelder_mead(lambda q: obj(np.concatenate([q, [0.0, 0.0, 0.0]])), best[1][:6].copy(), scales6, maxiter=600)
        if v6 < best[0]:
            best = (v6, np.concatenate([p6, [0.0, 0.0, 0.0]]))
        scales6 = scales6 * 0.5
    p9, v9 = nelder_mead(obj, best[1], np.array([1.0, 1.5, 15.0, 1.5, 6.0, 6.0, 0.02, 0.02, 0.02]), maxiter=1200)
    if v9 < best[0]:
        best = (v9, p9)
    log(f'  frame fit: mismatch {best[0]:.4f}, params={best[1].tolist()}')
    return best[1]

def douglas_peucker(pts, tol):
    if len(pts) <= 2:
        return list(pts)
    x0, y0 = pts[0]
    x1, y1 = pts[-1]
    dx, dy = x1 - x0, y1 - y0
    len2 = dx * dx + dy * dy
    max_d2 = -1.0
    idx = -1
    for i in range(1, len(pts) - 1):
        px, py = pts[i]
        if len2 == 0.0:
            d2 = (px - x0) ** 2 + (py - y0) ** 2
        else:
            t = max(0.0, min(1.0, ((px - x0) * dx + (py - y0) * dy) / len2))
            qx, qy = x0 + t * dx, y0 + t * dy
            d2 = (px - qx) ** 2 + (py - qy) ** 2
        if d2 > max_d2:
            max_d2 = d2
            idx = i
    if max_d2 > tol * tol:
        left = douglas_peucker(pts[:idx + 1], tol)
        right = douglas_peucker(pts[idx:], tol)
        return left[:-1] + right
    return [pts[0], pts[-1]]


def extract_partition_rings(L, tol=1.0, tol_inland=None, bg_land=None):
    """
    Extract simplified polygons from the planar label partition L (0..29, 255=bg)
    by simplifying each shared boundary arc once between junction nodes.
    Because adjacent territories share the exact same simplified arc vertices in
    opposite order, neighbouring polygons never overlap or leave gaps.
    tol_inland, when given, applies to arcs between two territories and, with the bool grid
    bg_land, to arcs between a territory and uncovered land; tol then applies to coasts.
    """
    if tol_inland is None:
        tol_inland = tol
    H, W = L.shape

    def edge_class(u, v):
        if u[1] == v[1]:
            cells = ((u[1] - 1, min(u[0], v[0])), (u[1], min(u[0], v[0])))
        else:
            cells = ((min(u[1], v[1]), u[0] - 1), (min(u[1], v[1]), u[0]))
        bg = [rc for rc in cells if lbl(*rc) == 255]
        if not bg:
            return 0
        r, c = bg[0]
        if bg_land is not None and 0 <= r < H and 0 <= c < W and bg_land[r, c]:
            return 0
        return 1

    def arc_tol(u, v):
        return tol if edge_class(u, v) else tol_inland

    def lbl(r, c):
        if 0 <= r < H and 0 <= c < W:
            return int(L[r, c])
        return 255

    dir_edges = {}
    adj_verts = collections.defaultdict(list)
    for y in range(H + 1):
        for x in range(W):
            top = lbl(y - 1, x)
            bot = lbl(y, x)
            if top != bot:
                u, v = (x, y), (x + 1, y)
                dir_edges[(u, v)] = (top, bot)
                dir_edges[(v, u)] = (bot, top)
                adj_verts[u].append(v)
                adj_verts[v].append(u)
    for y in range(H):
        for x in range(W + 1):
            left = lbl(y, x - 1)
            right = lbl(y, x)
            if left != right:
                u, v = (x, y), (x, y + 1)
                dir_edges[(u, v)] = (right, left)
                dir_edges[(v, u)] = (left, right)
                adj_verts[u].append(v)
                adj_verts[v].append(u)

    junctions = {v for v, nbs in adj_verts.items() if len(nbs) != 2}
    # Split arcs where a coast turns into an inland border, so each part gets its own tolerance.
    for v, nbs in adj_verts.items():
        if len(nbs) == 2 and edge_class(v, nbs[0]) != edge_class(v, nbs[1]):
            junctions.add(v)
    visited_dir = set()
    arcs_simplified = {}

    for u in list(junctions):
        for v in adj_verts[u]:
            if (u, v) in visited_dir:
                continue
            pts = [u, v]
            prev, cur = u, v
            while cur not in junctions:
                nbs = adj_verts[cur]
                nxt = nbs[0] if nbs[1] == prev else nbs[1]
                pts.append(nxt)
                prev, cur = cur, nxt
                if cur == u:
                    break
            for i in range(len(pts) - 1):
                visited_dir.add((pts[i], pts[i + 1]))
                visited_dir.add((pts[i + 1], pts[i]))
            simp = douglas_peucker(pts, arc_tol(pts[0], pts[1]))
            arcs_simplified[(pts[0], pts[1])] = simp
            rev = pts[::-1]
            arcs_simplified[(rev[0], rev[1])] = simp[::-1]

    for u, v in list(dir_edges.keys()):
        if (u, v) in visited_dir:
            continue
        loop = [u, v]
        prev, cur = u, v
        while cur != u:
            nbs = adj_verts[cur]
            nxt = nbs[0] if nbs[1] == prev else nbs[1]
            loop.append(nxt)
            prev, cur = cur, nxt
        for i in range(len(loop) - 1):
            visited_dir.add((loop[i], loop[i + 1]))
            visited_dir.add((loop[i + 1], loop[i]))
        pts_u = loop[:-1]
        i0 = min(range(len(pts_u)), key=lambda i: (pts_u[i][0] + pts_u[i][1], pts_u[i][0]))
        i1 = max(range(len(pts_u)), key=lambda i: (pts_u[i][0] + pts_u[i][1], pts_u[i][0]))
        if i0 > i1:
            i0, i1 = i1, i0
        arc1 = pts_u[i0:i1 + 1]
        arc2 = pts_u[i1:] + pts_u[:i0 + 1]
        for arc in (arc1, arc2):
            simp = douglas_peucker(arc, arc_tol(arc[0], arc[1]))
            arcs_simplified[(arc[0], arc[1])] = simp
            rev = arc[::-1]
            arcs_simplified[(rev[0], rev[1])] = simp[::-1]
        junctions.add(pts_u[i0])
        junctions.add(pts_u[i1])

    rings_by_t = {t: [] for t in range(30)}
    for t in range(30):
        t_out = collections.defaultdict(list)
        t_edges = set()
        for (u, v), (l_lbl, _) in dir_edges.items():
            if l_lbl == t:
                t_out[u].append(v)
                t_edges.add((u, v))
        while t_edges:
            u0, v0 = min(t_edges)
            cycle = [(u0, v0)]
            t_edges.remove((u0, v0))
            prev, cur = u0, v0
            while cur != u0:
                cands = [w for w in t_out[cur] if (cur, w) in t_edges]
                if len(cands) == 1:
                    nxt = cands[0]
                else:
                    dx, dy = cur[0] - prev[0], cur[1] - prev[1]
                    pref = [(dy, -dx), (dx, dy), (-dy, dx)]
                    nxt = next(
                        ((cur[0] + px, cur[1] + py) for px, py in pref if (cur[0] + px, cur[1] + py) in cands),
                        cands[0],
                    )
                t_edges.remove((cur, nxt))
                cycle.append((cur, nxt))
                prev, cur = cur, nxt

            start_idx = next(i for i, (a, _) in enumerate(cycle) if a in junctions)
            ordered = cycle[start_idx:] + cycle[:start_idx]
            poly = []
            i = 0
            while i < len(ordered):
                a, b = ordered[i]
                poly.extend(arcs_simplified[(a, b)][:-1])
                j = i + 1
                while j < len(ordered) and ordered[j][0] not in junctions:
                    j += 1
                i = j
            if len(poly) >= 3:
                rings_by_t[t].append(poly)
    return rings_by_t


def label_runs(L):
    """
    4-connected components of equal value in L, via row runs and union-find.
    Returns (comp, values, sizes, touches_edge): comp[r, c] is the component id.
    """
    H, W = L.shape
    parent = []

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    run_rows = []
    prev = []
    for r in range(H):
        row = L[r]
        cuts = np.flatnonzero(row[1:] != row[:-1]) + 1
        starts = np.concatenate(([0], cuts))
        ends = np.concatenate((cuts, [W]))
        cur = []
        j = 0
        for s, e in zip(starts.tolist(), ends.tolist()):
            v = int(row[s])
            rid = len(parent)
            parent.append(rid)
            while j < len(prev) and prev[j][1] <= s:
                j += 1
            k = j
            while k < len(prev) and prev[k][0] < e:
                if prev[k][2] == v:
                    a, b = find(prev[k][3]), find(rid)
                    if a != b:
                        parent[max(a, b)] = min(a, b)
                k += 1
            cur.append((s, e, v, rid))
        run_rows.append(cur)
        prev = cur

    roots = {}
    comp = np.empty((H, W), dtype=np.int32)
    values, sizes, edge = [], [], []
    for r, cur in enumerate(run_rows):
        for s, e, v, rid in cur:
            root = find(rid)
            cid = roots.get(root)
            if cid is None:
                cid = len(values)
                roots[root] = cid
                values.append(v)
                sizes.append(0)
                edge.append(False)
            comp[r, s:e] = cid
            sizes[cid] += e - s
            if r == 0 or r == H - 1 or s == 0 or e == W:
                edge[cid] = True
    return comp, values, sizes, edge


def shift4(a, fill):
    """The four 4-neighbour views of a (up, down, left, right), padded with fill."""
    p = np.pad(a, 1, mode='constant', constant_values=fill)
    return p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]


def dilate4(mask, n):
    for _ in range(n):
        u, d, l, r = shift4(mask, False)
        mask = mask | u | d | l | r
    return mask


def erode4(mask, n):
    for _ in range(n):
        u, d, l, r = shift4(mask, True)
        mask = mask & u & d & l & r
    return mask


def absorb_small_components(L, min_cells, keep_largest=True):
    """
    Gives each component smaller than min_cells (background holes included, unless they touch
    the edge) the most common label around it. A territory's largest component is kept.
    """
    comp, values, sizes, edge = label_runs(L)
    largest = {}
    for cid, (v, s) in enumerate(zip(values, sizes)):
        if v != 255 and s > largest.get(v, (-1, 0))[1]:
            largest[v] = (cid, s)
    keep_ids = {cid for cid, _ in largest.values()} if keep_largest else set()
    small = [
        cid for cid, (v, s, e) in enumerate(zip(values, sizes, edge))
        if s < min_cells and cid not in keep_ids and not (v == 255 and e)
    ]
    if not small:
        return L, 0
    out = L.copy()
    small_set = np.zeros(len(values), dtype=bool)
    small_set[small] = True
    hit = small_set[comp]
    rows, cols = np.nonzero(hit)
    H, W = L.shape
    nbs = collections.defaultdict(collections.Counter)
    for r, c in zip(rows.tolist(), cols.tolist()):
        cid = comp[r, c]
        for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            nr, nc = r + dr, c + dc
            if 0 <= nr < H and 0 <= nc < W and comp[nr, nc] != cid:
                nbs[cid][int(L[nr, nc])] += 1
    for cid in small:
        fill = nbs[cid].most_common(1)[0][0] if nbs[cid] else 255
        out[comp == cid] = fill
    return out, len(small)


# Coastline clipping, in EARTHMAP.PNG cells (8192x4096, about 0.044 degrees).
CLIP_CLOSE_CELLS = 1       # closing radius on the land mask; fills one-cell fjords and inlets
CLIP_LAKE_CELLS = 600      # enclosed water below this many cells counts as land (keeps the Great Lakes)
CLIP_GROW_CELLS = 22       # how far a territory may grow onto uncovered coastal land
CLIP_ISLAND_CELLS = 100    # territory pieces below this many cells are dropped or merged
WATER_TERRITORIES = {'Europe': (19,)}


def build_clipped_partition(cont, click, params, earth_land):
    """
    Resamples the click-map partition onto the EARTHMAP.PNG grid around the continent and
    clips it to the Earth's land: overshoot onto the sea is cut, coastal land the original
    outlines just miss is taken by the nearest territory, and small pieces are merged.
    Water territories (Europe 19, the Black Sea) keep their water and take the sea their
    neighbours overshoot onto. Returns (L, r0, c0, land) with L the label grid (255 = none)
    and land the land mask it was clipped to.
    """
    He, We = earth_land.shape
    water_ids = WATER_TERRITORIES.get(cont, ())

    ys, xs = np.nonzero(click < 30)
    plat, plon, ok = inverse_ortho(params, xs.astype(float) + 0.5, ys.astype(float) + 0.5)
    margin = 2.0
    la0, la1 = float(plat[ok].min()) - margin, float(plat[ok].max()) + margin
    lo0, lo1 = float(plon[ok].min()) - margin, float(plon[ok].max()) + margin
    r0 = max(0, int((90.0 - la1) / 180.0 * He))
    r1 = min(He, int((90.0 - la0) / 180.0 * He) + 1)
    c0 = max(0, int((lo0 + 180.0) / 360.0 * We))
    c1 = min(We, int((lo1 + 180.0) / 360.0 * We) + 1)

    rr, cc = np.mgrid[r0:r1, c0:c1]
    lat = 90.0 - (rr + 0.5) * 180.0 / He
    lon = (cc + 0.5) * 360.0 / We - 180.0
    X, Y, front = forward_ortho(params, lat, lon)
    xi = np.floor(X).astype(int)
    yi = np.floor(Y).astype(int)
    inside = front & (xi >= 0) & (xi < click.shape[1]) & (yi >= 0) & (yi < click.shape[0])
    L = np.full(lat.shape, 255, dtype=np.uint8)
    L[inside] = click[yi[inside], xi[inside]]
    L[L >= 30] = 255
    del rr, cc, X, Y, front, xi, yi, inside

    # Lakes are found before the closing, which would otherwise seal straits and turn seas such as Marmara into lakes.
    land = earth_land[r0:r1, c0:c1].copy()
    wcomp, wvals, wsizes, wedge = label_runs(land.astype(np.uint8))
    lakes = np.array(
        [v == 0 and s < CLIP_LAKE_CELLS and not e for v, s, e in zip(wvals, wsizes, wedge)], dtype=bool
    )
    land |= lakes[wcomp]
    del wcomp
    land = erode4(dilate4(land, CLIP_CLOSE_CELLS), CLIP_CLOSE_CELLS) | land

    is_water_t = np.isin(L, water_ids) if water_ids else np.zeros(L.shape, dtype=bool)

    # Sea between a water territory and the coast goes to the water territory.
    if water_ids:
        wt = water_ids[0]
        for _ in range(CLIP_GROW_CELLS * 3):
            u, d, l, r = shift4(L == wt, False)
            take = (~land) & (L != 255) & (L != wt) & (u | d | l | r)
            if not take.any():
                break
            L[take] = wt
        is_water_t = np.isin(L, water_ids)

    overshoot = (~land) & (L != 255) & ~is_water_t
    L[overshoot] = 255

    # Uncovered land near the sea goes to the territory next to it.
    near_sea = distance_transform_chamfer(~land, CLIP_GROW_CELLS + 2) <= CLIP_GROW_CELLS
    grow_ok = land & near_sea
    for _ in range(CLIP_GROW_CELLS):
        free = (L == 255) & grow_ok
        if not free.any():
            break
        src = np.where(np.isin(L, water_ids), np.uint8(255), L) if water_ids else L
        nb = shift4(src, np.uint8(255))
        new = L.copy()
        changed = False
        for view in nb:
            take = free & (new == 255) & (view != 255)
            if take.any():
                new[take] = view[take]
                changed = True
        L = new
        if not changed:
            break

    L, merged = absorb_small_components(L, CLIP_ISLAND_CELLS)
    print(f'  [{cont} clip] grid {L.shape[1]}x{L.shape[0]} cells, overshoot cut={int(overshoot.sum())}, small pieces merged={merged}')
    return L, r0, c0, land


def point_in_poly(x, y, poly):
    inside = False
    n = len(poly)
    for i in range(n):
        x0, y0 = poly[i]
        x1, y1 = poly[(i + 1) % n]
        if (y0 > y) != (y1 > y):
            xint = x0 + (y - y0) * (x1 - x0) / (y1 - y0)
            if x < xint:
                inside = not inside
    return inside


def seg_dist2(a, b, c, d):
    def pt_seg(p, q0, q1):
        vx, vy = q1[0] - q0[0], q1[1] - q0[1]
        l2 = vx * vx + vy * vy
        if l2 == 0.0:
            return (p[0] - q0[0]) ** 2 + (p[1] - q0[1]) ** 2
        t = max(0.0, min(1.0, ((p[0] - q0[0]) * vx + (p[1] - q0[1]) * vy) / l2))
        return (p[0] - (q0[0] + t * vx)) ** 2 + (p[1] - (q0[1] + t * vy)) ** 2

    def ccw(p1, p2, p3):
        return (p3[1] - p1[1]) * (p2[0] - p1[0]) - (p2[1] - p1[1]) * (p3[0] - p1[0])

    d1, d2 = ccw(c, d, a), ccw(c, d, b)
    d3, d4 = ccw(a, b, c), ccw(a, b, d)
    if ((d1 > 0 and d2 < 0) or (d1 < 0 and d2 > 0)) and ((d3 > 0 and d4 < 0) or (d3 < 0 and d4 > 0)):
        return 0.0
    return min(pt_seg(a, c, d), pt_seg(b, c, d), pt_seg(c, a, b), pt_seg(d, a, b))


def proper_segment_crossing(a, b, c, d):
    """True iff segments ab and cd cross properly in their interiors."""
    def ccw(p1, p2, p3):
        return (p3[1] - p1[1]) * (p2[0] - p1[0]) - (p2[1] - p1[1]) * (p3[0] - p1[0])

    d1, d2 = ccw(c, d, a), ccw(c, d, b)
    d3, d4 = ccw(a, b, c), ccw(a, b, d)
    return ((d1 > 1e-10 and d2 < -1e-10) or (d1 < -1e-10 and d2 > 1e-10)) and (
        (d3 > 1e-10 and d4 < -1e-10) or (d3 < -1e-10 and d4 > 1e-10)
    )


def validate_geometry(continent, rings_geo, centres_geo, rules):
    """Verify ring counts, interior reticles, zero overlap, and WDTRULES.INI adjacency."""
    def bbox(r):
        la = [p[0] for p in r]
        lo = [p[1] for p in r]
        return min(la), max(la), min(lo), max(lo)

    def near(ba, bb, m):
        return ba[0] <= bb[1] + m and bb[0] <= ba[1] + m and ba[2] <= bb[3] + m and bb[2] <= ba[3] + m

    boxes = {t: [bbox(r) for r in rings_geo[t]] for t in range(30)}

    def pts_to_segs2(P, Q):
        q0 = Q
        q1 = np.roll(Q, -1, axis=0)
        v = q1 - q0
        l2 = np.maximum((v * v).sum(1), 1e-18)
        w = P[:, None, :] - q0[None, :, :]
        t = np.clip((w * v[None]).sum(2) / l2[None], 0.0, 1.0)
        c = q0[None] + t[..., None] * v[None]
        return float(((P[:, None, :] - c) ** 2).sum(2).min())

    # With no proper crossings (checked above), the distance between two rings is a vertex-to-segment distance.
    def ring_dist(a, b):
        best = 1e18
        for ra in rings_geo[a]:
            for rb in rings_geo[b]:
                P, Q = np.array(ra), np.array(rb)
                best = min(best, pts_to_segs2(P, Q), pts_to_segs2(Q, P))
        return float(np.sqrt(best))

    for t in range(30):
        assert len(rings_geo[t]) >= 1, f'{continent}{t:02d} has no rings'
        clat, clon = centres_geo[t]
        assert sum(point_in_poly(clat, clon, r) for r in rings_geo[t]) % 2 == 1, (
            f'{continent}{t:02d} centre ({clat:.3f},{clon:.3f}) not inside polygon'
        )

    # Check zero proper edge crossings and zero interior overlap across all pairs
    crossings = 0
    for a in range(30):
        for b in range(a + 1, 30):
            for ra, ba in zip(rings_geo[a], boxes[a]):
                na = len(ra)
                for rb, bb in zip(rings_geo[b], boxes[b]):
                    if not near(ba, bb, 1e-6):
                        continue
                    nb = len(rb)
                    for i in range(na):
                        a0, a1 = ra[i], ra[(i + 1) % na]
                        for j in range(nb):
                            if proper_segment_crossing(a0, a1, rb[j], rb[(j + 1) % nb]):
                                crossings += 1
                    # Also check edge midpoints of a strictly inside b (not on boundary)
                    # Note: shared edges have midpoint on boundary, so skip shared vertices
                    rb_set = set((round(p[0], 4), round(p[1], 4)) for p in rb)
                    for i in range(na):
                        p0, p1 = ra[i], ra[(i + 1) % na]
                        k0 = (round(p0[0], 4), round(p0[1], 4))
                        k1 = (round(p1[0], 4), round(p1[1], 4))
                        if k0 in rb_set and k1 in rb_set:
                            continue
                        mx, my = 0.5 * (p0[0] + p1[0]), 0.5 * (p0[1] + p1[1])
                        # Check distance to rb > 1e-6 before point_in_poly
                        d2 = min(seg_dist2((mx, my), (mx, my), rb[j], rb[(j + 1) % nb]) for j in range(nb))
                        if d2 > 1e-8 and point_in_poly(mx, my, rb):
                            crossings += 1
    assert crossings == 0, f'{continent}: detected {crossings} polygon overlaps/crossings!'

    # Check WDTRULES.INI Adjacent= pairs
    adj_pairs = []
    non_adj_touch = []
    for a in range(30):
        sec = f'{continent}{a:02d}'
        adj_a = [int(v) for v in rules[sec]['Adjacent'].split(',') if v]
        for b in adj_a:
            if b <= a:
                continue
            adj_pairs.append((ring_dist(a, b), a, b))
        for b in range(a + 1, 30):
            if b in adj_a:
                continue
            if not any(near(ba, bb, 0.05) for ba in boxes[a] for bb in boxes[b]):
                continue
            d_deg = ring_dist(a, b)
            if d_deg < 0.05:
                non_adj_touch.append((float(d_deg), a, b))

    touching = sum(1 for d, _, _ in adj_pairs if d < 1e-4)
    max_gap = max(d for d, _, _ in adj_pairs)
    return {
        'rings': sum(len(rings_geo[t]) for t in range(30)),
        'pts_min': min(len(r) for t in range(30) for r in rings_geo[t]),
        'pts_med': int(np.median([len(r) for t in range(30) for r in rings_geo[t]])),
        'pts_max': max(len(r) for t in range(30) for r in rings_geo[t]),
        'overlaps': crossings,
        'adj_total': len(adj_pairs),
        'adj_touching': touching,
        'adj_max_deg': max_gap,
        'non_adj_touch': len(non_adj_touch),
    }


def render_preview(earth_arr, data, rules, out_path):
    """
    Render EARTHMAP.PNG cropped to North America and Europe side by side,
    with semi-transparent faction tinting, crisp territory outlines,
    reticle dots, and territory index numbers.
    """
    H_e, W_e, _ = earth_arr.shape
    crops = [
        ('NorthAmerica', (14.0, 56.0), (-130.0, -58.0)),
        ('Europe', (26.0, 73.0), (-14.0, 50.0)),
    ]
    target_h = 1040
    panels = []

    font = None
    for font_name in ('arialbd.ttf', 'DejaVuSans-Bold.ttf', 'seguisb.ttf', 'arial.ttf'):
        try:
            font = ImageFont.truetype(font_name, 16)
            font_hdr = ImageFont.truetype(font_name, 22)
            break
        except OSError:
            continue
    if font is None:
        font = ImageFont.load_default()
        font_hdr = font

    faction_fill = {
        'GDI': (235, 175, 45, 58),
        'Nod': (225, 55, 55, 58),
        'Contested': (75, 220, 235, 70),
    }
    faction_line = {
        'GDI': (255, 200, 75, 235),
        'Nod': (255, 90, 90, 235),
        'Contested': (120, 245, 255, 255),
    }

    for cont, (la_min, la_max), (lo_min, lo_max) in crops:
        y0 = max(0, int((90.0 - la_max) / 180.0 * H_e))
        y1 = min(H_e, int((90.0 - la_min) / 180.0 * H_e))
        x0 = max(0, int((lo_min + 180.0) / 360.0 * W_e))
        x1 = min(W_e, int((lo_max + 180.0) / 360.0 * W_e))

        sub = earth_arr[y0:y1, x0:x1]
        land = sub[..., 0] > 127
        ink = sub[..., 1].astype(np.float32) / 255.0

        # Style Earth base: dark slate ocean, charcoal land, bright coastline/border ink
        rgb = np.empty((sub.shape[0], sub.shape[1], 3), dtype=np.float32)
        rgb[~land] = (14.0, 24.0, 38.0)
        rgb[land] = (40.0, 52.0, 48.0)
        rgb = rgb * (1.0 - 0.65 * ink[..., None]) + np.array([125.0, 165.0, 175.0]) * (0.65 * ink[..., None])
        base = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), 'RGB')

        scale = target_h / sub.shape[0]
        pw = int(round(sub.shape[1] * scale))
        base = base.resize((pw, target_h), Image.Resampling.BILINEAR).convert('RGBA')
        overlay = Image.new('RGBA', (pw, target_h), (0, 0, 0, 0))
        draw = ImageDraw.Draw(overlay)

        def to_px(lat, lon):
            gx = (lon + 180.0) / 360.0 * W_e - x0
            gy = (90.0 - lat) / 180.0 * H_e - y0
            return gx * scale, gy * scale

        rings_geo = data[cont]['rings']
        centres_geo = data[cont]['centres']

        for t in range(30):
            start = rules[f'{cont}{t:02d}']['Start']
            fill_c = faction_fill.get(start, (180, 180, 180, 55))
            for r in rings_geo[t]:
                pts = [to_px(la, lo) for la, lo in r]
                draw.polygon(pts, fill=fill_c)

        for t in range(30):
            start = rules[f'{cont}{t:02d}']['Start']
            line_c = faction_line.get(start, (220, 220, 220, 235))
            for r in rings_geo[t]:
                pts = [to_px(la, lo) for la, lo in r]
                draw.line(pts + [pts[0]], fill=line_c, width=2)

        for t in range(30):
            clat, clon = centres_geo[t]
            cx, cy = to_px(clat, clon)
            draw.ellipse((cx - 3, cy - 3, cx + 3, cy + 3), fill=(255, 255, 255, 220), outline=(0, 0, 0, 220))
            label = str(t)
            for ox, oy in ((-1, -1), (1, -1), (-1, 1), (1, 1), (0, -1), (0, 1), (-1, 0), (1, 0)):
                draw.text((cx + ox, cy - 11 + oy), label, fill=(0, 0, 0, 255), font=font, anchor='mm')
            draw.text((cx, cy - 11), label, fill=(255, 255, 255, 255), font=font, anchor='mm')

        panel = Image.alpha_composite(base, overlay).convert('RGB')
        pdraw = ImageDraw.Draw(panel)
        hdr = f'{cont} (0..29)  fit med {data[cont]["med_km"]:.0f}km / p80 {data[cont]["p80_km"]:.0f}km'
        pdraw.rectangle((0, 0, pw, 36), fill=(10, 14, 20))
        pdraw.text((14, 7), hdr, fill=(235, 205, 120), font=font_hdr)
        panels.append(panel)

    gap = 12
    total_w = sum(p.width for p in panels) + gap
    canvas = Image.new('RGB', (total_w, target_h), (8, 10, 14))
    x_off = 0
    for p in panels:
        canvas.paste(p, (x_off, 0))
        x_off += p.width + gap
    canvas.save(out_path)


def main():
    default_game = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
    parser = argparse.ArgumentParser(description='Extract georeferenced WDT territory polygons to Shell/WDTMAP_V2.TXT')
    parser.add_argument('--game', default=default_game, help='Game root folder (default: repo root)')
    parser.add_argument('--work', default=None, help='work_wdt folder (default: <game>/modernization/work_wdt)')
    parser.add_argument('--out', default=None, help='Output WDTMAP_V2.TXT path (default: <game>/Shell/WDTMAP_V2.TXT)')
    parser.add_argument('--preview', default=None, help='Preview PNG path (default: <script dir>/wdtmap_v2_preview.png)')
    parser.add_argument('--tol', type=float, default=2.0, help='Douglas-Peucker tolerance for coasts, in EARTHMAP.PNG cells (default: 2.0)')
    parser.add_argument('--tol-inland', type=float, default=4.0, help='Douglas-Peucker tolerance for borders between territories, in EARTHMAP.PNG cells (default: 4.0)')
    parser.add_argument('--refit-movie', action='append', default=[], metavar='CONTINENT=PNG',
                        help='Fit CONTINENT to its tour movie frame (frame 49 as PNG) instead of using MOVIE_FIT; prints the parameters')
    parser.add_argument('--outline-fit', action='store_true', help='Use the click-blob outline fit for every continent (ignore MOVIE_FIT)')
    args = parser.parse_args()
    refit = dict(item.split('=', 1) for item in args.refit_movie)

    game = args.game
    work_dir = args.work or os.path.join(game, 'modernization', 'work_wdt')
    out_txt = args.out or os.path.join(game, 'Shell', 'WDTMAP_V2.TXT')
    preview_png = args.preview or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wdtmap_v2_preview.png')

    wdtmap_ini = parse_ini(resolve_work_file(work_dir, 'WDTMAP.INI'))
    wdtrules_ini = parse_ini(os.path.join(game, 'WDTRULES.INI'))

    earth_path = os.path.join(game, 'Shell', 'EARTHMAP.PNG')
    earth_arr = np.asarray(Image.open(earth_path))
    earth_land = earth_arr[..., 0] > 127

    vec_path = os.path.join(game, 'Shell', 'EARTHVEC.BIN')
    vec_info = read_earthvec_summary(vec_path)
    print(f'EARTHMAP.PNG {earth_arr.shape[:2][::-1]}, EARTHVEC.BIN v{vec_info[0]} ({vec_info[1]} levels, {vec_info[3]} finest land rings)')

    # 2x-downsampled coastline points for fast georeferencing
    e_sub = earth_land[::2, ::2]
    pe = np.pad(e_sub, 1, mode='edge')
    e_erode = pe[:-2, 1:-1] & pe[2:, 1:-1] & pe[1:-1, :-2] & pe[1:-1, 2:] & e_sub
    e_edge = e_sub & ~e_erode
    eys, exs = np.nonzero(e_edge)
    H2, W2 = e_sub.shape
    clat = 90.0 - (eys + 0.5) / H2 * 180.0
    clon = (exs + 0.5) / W2 * 360.0 - 180.0

    continents = [wdtmap_ini['MAPS'][k] for k in sorted(wdtmap_ini['MAPS'], key=int)]
    out_lines = [
        '# World Domination Tour territory geometry as lat/lon data, for code/shellmapsel.cpp.',
        '# Generated by modernization/tools/wdt/extract_wdt_map.py; do not edit by hand.',
        '# territory CONTINENT INDEX lat lon    reticle/centre of territory INDEX (0..29) on CONTINENT',
        '# ring CONTINENT INDEX lat lon ...     a boundary ring (even-odd if multiple rings) in lat/lon',
    ]

    extracted = {}
    for cont in continents:
        click_name = wdtmap_ini[cont]['ClickMap']
        click_path = resolve_work_file(work_dir, click_name)
        raw_click = np.asarray(Image.open(click_path))

        mapping, map_notes = derive_color_mapping(raw_click, wdtmap_ini, cont)
        for note in map_notes:
            print(f'  [{cont} Target note] {note}')

        clean_click, removed_vals, specks = clean_clickmap(raw_click)
        if removed_vals or specks:
            print(f'  [{cont} cleanup] stray invalid pixels={removed_vals}, isolated <10px specks={specks}')

        cfg = CONTINENT_FIT_CONFIG[cont]
        params, med_km, p80_km = fit_projection(clean_click, earth_land, e_edge, clat, clon, cfg)
        print(f'  [{cont} fit] median={med_km:.1f} km, p80={p80_km:.1f} km, params={np.round(params, 4).tolist()}')
        if cont in refit:
            params = fit_movie_frame(refit[cont], params, earth_land, log=lambda m: print(f'  [{cont} fit]{m}'))
        elif cont in MOVIE_FIT and not args.outline_fit:
            params = np.array(MOVIE_FIT[cont], dtype=float)
            print(f'  [{cont} fit] georeferenced from the tour movie frame: {np.round(params, 4).tolist()}')

        grid, g_r0, g_c0, grid_land = build_clipped_partition(cont, clean_click, params, earth_land)
        rings_px = extract_partition_rings(grid, tol=args.tol, tol_inland=args.tol_inland, bg_land=grid_land)
        He, We = earth_land.shape

        rings_geo = {}
        centres_geo = {}
        for t in range(30):
            sec_name = wdtmap_ini[cont][f'Territory{t:02d}']
            assert sec_name == f'{cont}{t:02d}', f'Index mismatch: {sec_name}'
            assert wdtmap_ini[sec_name]['Name'] == wdtrules_ini[sec_name]['Name'], (
                f'Name mismatch for {sec_name}: {wdtmap_ini[sec_name]["Name"]} vs {wdtrules_ini[sec_name]["Name"]}'
            )

            rings_geo[t] = []
            for r_px in rings_px[t]:
                lats = [90.0 - (g_r0 + y) * 180.0 / He for _, y in r_px]
                lons = [(g_c0 + x) * 360.0 / We - 180.0 for x, _ in r_px]
                rings_geo[t].append(list(zip(lats, lons)))

            def inside_t(la, lo):
                return sum(point_in_poly(la, lo, r) for r in rings_geo[t]) % 2 == 1

            tx, ty = map(float, wdtmap_ini[sec_name]['Target'].split(','))
            tlat, tlon, tok = inverse_ortho(params, np.array([tx]), np.array([ty]))
            clat_t, clon_t = float(tlat[0]), float(tlon[0])
            # The reticle must sit inside its clipped outline; otherwise take the nearest cell that does.
            if not inside_t(clat_t, clon_t):
                ys_t, xs_t = np.nonzero(grid == t)
                cell_lat = 90.0 - (g_r0 + ys_t + 0.5) * 180.0 / He
                cell_lon = (g_c0 + xs_t + 0.5) * 360.0 / We - 180.0
                d2 = (cell_lat - clat_t) ** 2 + ((cell_lon - clon_t) * np.cos(clat_t * D)) ** 2
                # Prefer cells a little way in from the edge so the reticle does not sit on the coast.
                deep = erode4(grid == t, 6)[ys_t, xs_t]
                order = np.lexsort((d2, ~deep))
                for k in order[:5000]:
                    cand_lat, cand_lon = float(cell_lat[k]), float(cell_lon[k])
                    if inside_t(cand_lat, cand_lon):
                        clat_t, clon_t = cand_lat, cand_lon
                        break
            centres_geo[t] = (clat_t, clon_t)

        stats = validate_geometry(cont, rings_geo, centres_geo, wdtrules_ini)
        print(
            f'  [{cont} validate] rings={stats["rings"]} pts(min/med/max)={stats["pts_min"]}/{stats["pts_med"]}/{stats["pts_max"]} '
            f'overlaps={stats["overlaps"]} adj_touching={stats["adj_touching"]}/{stats["adj_total"]} '
            f'adj_max_gap={stats["adj_max_deg"]:.3f}deg non_adj_touch={stats["non_adj_touch"]}'
        )

        out_lines.append(f'# {cont}: fit median {med_km:.0f} km, p80 {p80_km:.0f} km')
        for t in range(30):
            clat_t, clon_t = centres_geo[t]
            out_lines.append(f'territory {cont} {t} {clat_t:.3f} {clon_t:.3f}')
            for r in rings_geo[t]:
                pts_str = ' '.join(f'{la:.4f} {lo:.4f}' for la, lo in r)
                out_lines.append(f'ring {cont} {t} {pts_str}')

        extracted[cont] = {
            'rings': rings_geo,
            'centres': centres_geo,
            'med_km': med_km,
            'p80_km': p80_km,
            'stats': stats,
        }

    os.makedirs(os.path.dirname(os.path.abspath(out_txt)), exist_ok=True)
    with open(out_txt, 'w', encoding='ascii', newline='\n') as f:
        f.write('\n'.join(out_lines) + '\n')
    print(f'wrote {out_txt} ({len(out_lines)} lines)')

    os.makedirs(os.path.dirname(os.path.abspath(preview_png)), exist_ok=True)
    render_preview(earth_arr, extracted, wdtrules_ini, preview_png)
    print(f'wrote {preview_png}')


if __name__ == '__main__':
    main()
