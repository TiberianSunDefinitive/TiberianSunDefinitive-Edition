#!/usr/bin/env python3
"""
Rebuilds the territory rings of Shell\\CAMPAIGNMAP.TXT from geography.

extract_mapsel.py traced the original map-selection screens' hand-painted overlays. Those
blobs are cut by the 640 x 400 movie frame (the straight edges), carry the art's lakes as
holes, drop scraps of islands, and do not follow the real coast and borders. This tool keeps
what the original screens said (who held which ground, where the regions on offer were) and
redraws it on geography: Natural Earth 1:10m provinces are the building blocks, each takes
the side whose overlay covers most of its part inside the original frame, provinces the frame
cut off inherit from their country, the result is smoothed and cut to the 1:10m land mask.

Usage: py build_campaign.py <CAMPAIGNMAP.TXT in> <CAMPAIGNMAP.TXT out> [--only LABEL...] [--report JSON]
Needs: numpy, scipy, pillow, shapely, scikit-image, pyshp, and the Natural Earth files (natural.py).
"""
import sys, os, json, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *
import natural
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'mapsel'))
import georef
from scipy import ndimage
from skimage import measure
from shapely.geometry import Polygon, MultiPolygon, Point, box
from shapely.ops import unary_union
from shapely.strtree import STRtree

CELL = 0.02
KM = 111.32
HOLE_KM2 = 100000.0
PART_KM2 = 1500.0
PART_T_KM2 = 600.0
OPEN = 0.025
THIN = 0.08
SMOOTH = 14.0
# The frame cut Turkey along its whole length on the NOD00-NOD05 screens; with no rival side in it,
# a simple majority of its visible ground carries to the Black Sea coast.
WHOLE = {'TUR'}
WHOLE_SHARE = 0.5
FITS =os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'mapsel', 'work', 'fits.json')
HEADER_NOTE = ('# Held ground and regions on offer as lat/lon data. Who holds what comes from the original screens (extract_mapsel.py); the shapes are drawn by\n'
               '# modernization/tools/territories (build_campaign.py, build_firestorm.py) from province and 1:10m coast geometry. Do not edit by hand.')
FRAME_PX = [(2, 2), (637, 2), (637, 134), (570, 134), (406, 300), (2, 300)]


def frame_polygon(params):
    pts = []
    n = len(FRAME_PX)
    for i in range(n):
        x0, y0 = FRAME_PX[i]
        x1, y1 = FRAME_PX[(i + 1) % n]
        steps = int(max(abs(x1 - x0), abs(y1 - y0)))
        for s in range(steps):
            pts.append((x0 + (x1 - x0) * s / steps, y0 + (y1 - y0) * s / steps))
    pts = np.array(pts, float)
    lat, lon, ok = georef.inverse(params, pts[:, 0], pts[:, 1])
    return Polygon(np.stack([lon[ok], lat[ok]], 1)).buffer(0)


class Grid:
    def __init__(self, bounds):
        lo0, la0, lo1, la1 = bounds
        self.lo0 = math.floor(lo0 / CELL) * CELL
        self.la1 = math.ceil(la1 / CELL) * CELL
        self.cols = int(math.ceil((lo1 - self.lo0) / CELL)) + 1
        self.rows = int(math.ceil((self.la1 - la0) / CELL)) + 1
        self.lat = self.la1 - (np.arange(self.rows) + 0.5) * CELL
        self.weight = np.cos(np.radians(self.lat))[:, None] * np.ones((1, self.cols))

    def px(self, xy):
        return [((lo - self.lo0) / CELL, (self.la1 - la) / CELL) for lo, la in xy]


def land_raster(grid, land_geoms):
    polys = sorted(land_geoms, key=lambda g: -g.area)
    img = Image.new('1', (grid.cols, grid.rows), 0)
    d = ImageDraw.Draw(img)
    for p in polys:
        for part in (p.geoms if hasattr(p, 'geoms') else [p]):
            if part.geom_type != 'Polygon':
                continue
            d.polygon(grid.px(part.exterior.coords), fill=1)
            for h in part.interiors:
                d.polygon(grid.px(h.coords), fill=0)
    return np.asarray(img, bool)


def ring_raster(grid, rings):
    """Even-odd fill of lat/lon rings of one layer."""
    out = np.zeros((grid.rows, grid.cols), bool)
    for v in rings:
        xy = grid.px([(lo, la) for la, lo in v])
        xs = [q[0] for q in xy]
        ys = [q[1] for q in xy]
        x0, x1 = max(0, int(min(xs)) - 1), min(grid.cols, int(max(xs)) + 2)
        y0, y1 = max(0, int(min(ys)) - 1), min(grid.rows, int(max(ys)) + 2)
        if x1 <= x0 or y1 <= y0:
            continue
        img = Image.new('1', (x1 - x0, y1 - y0), 0)
        ImageDraw.Draw(img).polygon([(x - x0, y - y0) for x, y in xy], fill=1)
        out[y0:y1, x0:x1] ^= np.asarray(img, bool)
    return out


def km2_of(geom):
    c = geom.centroid
    return geom.area * KM * KM * math.cos(math.radians(c.y))


class World:
    def __init__(self):
        data = natural.load()
        self.atoms = data['atoms']
        for a in self.atoms:
            a['area'] = km2_of(a['geom'])
        self.geoms = [a['geom'] for a in self.atoms]
        self.tree = STRtree(self.geoms)
        self.land_parts = list(data['land'].geoms)
        self.land_tree = STRtree(self.land_parts)
        self.fits = json.load(open(FITS))


def main():
    args = sys.argv[1:]
    only = []
    report_path = None
    if '--report' in args:
        i = args.index('--report')
        report_path = args[i + 1]
        del args[i:i + 2]
    if '--only' in args:
        i = args.index('--only')
        only = args[i + 1:]
        args = args[:i]
    src, dst = args[0], args[1]
    world = World()
    stages = read_campaign(src)
    head = []
    blocks = []
    cur = None
    for ln in open(src).read().split('\n'):
        w = ln.split()
        if w and w[0] == 'stage':
            cur = dict(label=w[1], lines=[ln], old=[])
            blocks.append(cur)
        elif cur is None:
            head.append(ln)
        elif w and w[0] == 'ring':
            cur['old'].append(ln)
        elif ln.strip():
            cur['lines'].append(ln)
    report = {}
    head = [HEADER_NOTE if l.startswith('# Generated by') else l for l in head]
    text = '\n'.join(head).rstrip('\n') + '\n'
    for b in blocks:
        label = b['label']
        if only and label not in only:
            rings = None
        else:
            res = build_stage(world, label, stages[label])
            rings = res['rings']
            report[label] = res['report']
            print(label, res['report'].get('counts'), flush=True)
        body = [l for l in b['lines'] if not l.startswith('target')]
        targets = [l for l in b['lines'] if l.startswith('target')]
        text += '\n'.join(body) + '\n'
        if rings is None:
            text += '\n'.join(b['old']) + ('\n' if b['old'] else '')
        else:
            for layer, ring in rings:
                text += 'ring %s %s\n' % (layer, ' '.join('%.4f %.4f' % (la, lo) for la, lo in ring))
        text += '\n'.join(targets) + ('\n' if targets else '')
    open(dst, 'w', newline='\n').write(text)
    if report_path:
        json.dump(report, open(report_path, 'w'), indent=1)


def build_stage(world, label, st):
    atoms, geoms, tree = world.atoms, world.geoms, world.tree
    p = np.array(world.fits[st['vq']]['params'])
    frame = frame_polygon(p)
    rings_by = {}
    for k, v in st['rings']:
        rings_by.setdefault(k, []).append(v)
    allpts = np.vstack([v for k, v in st['rings']])
    fb = frame.bounds
    bounds = (min(fb[0], allpts[:, 1].min()) - 0.5, min(fb[1], allpts[:, 0].min()) - 0.5,
              max(fb[2], allpts[:, 1].max()) + 0.5, max(fb[3], allpts[:, 0].max()) + 0.5)
    grid = Grid(bounds)
    A, L = raster_world(world, grid, bounds)
    fimg = Image.new('1', (grid.cols, grid.rows), 0)
    ImageDraw.Draw(fimg).polygon(grid.px(frame.exterior.coords), fill=1)
    F = np.asarray(fimg, bool)
    keys = sorted({int(k[1:]) for k in rings_by if k[0] == 'T'} | {t[0] for t in st['targets']})
    slot = {k: 3 + n for n, k in enumerate(keys)}
    O = np.zeros((grid.rows, grid.cols), np.int16)
    for lay, val in (('G', 1), ('N', 2)):
        O[ring_raster(grid, rings_by.get(lay, []))] = val
    for k in keys:
        O[ring_raster(grid, rings_by.get('T%d' % k, []))] = slot[k]
    nlab = 3 + len(keys)
    mask = L & F
    w = grid.weight
    n_at = len(atoms) + 1
    tot = np.bincount(A[mask], weights=w[mask], minlength=n_at)
    land_all = np.bincount(A[L], weights=w[L], minlength=n_at)
    per = np.zeros((n_at, nlab))
    for lab in range(nlab):
        m = mask & (O == lab)
        per[:, lab] = np.bincount(A[m], weights=w[m], minlength=n_at)
    ids = [int(i) for i in np.unique(A[A > 0])]
    owner = {}
    frac = {}
    for i in ids:
        a = i - 1
        if tot[i] < 25 or tot[i] < 0.12 * max(land_all[i], 1):
            continue
        f = per[i] / tot[i]
        frac[a] = f
        best = int(np.argmax(f[1:])) + 1
        owner[a] = best if f[best] >= (0.42 if best >= 3 else 0.5) else 0
    bycountry = {}
    for a in frac:
        bycountry.setdefault(atoms[a]['adm0'], []).append(a)
    for i in ids:
        a = i - 1
        if a in owner:
            continue
        members = bycountry.get(atoms[a]['adm0'], [])
        if not members:
            owner[a] = 0
            continue
        agg = sum(per[m + 1] for m in members)
        t = sum(tot[m + 1] for m in members)
        f = agg / max(t, 1)
        best = int(np.argmax(f[1:])) + 1
        need = WHOLE_SHARE if atoms[a]['adm0'] in WHOLE and f[2 if best == 1 else 1] < 0.05 else 0.6
        owner[a] = best if (f[best] >= need and best < 3) else 0
    # Provinces wholly beyond the stage's raster (the Black Sea coast) are not in ids.
    for c in WHOLE & set(bycountry):
        members = bycountry[c]
        f = sum(per[m + 1] for m in members) / max(sum(tot[m + 1] for m in members), 1)
        best = int(np.argmax(f[1:3])) + 1
        if f[best] >= WHOLE_SHARE and f[3 - best] < 0.05:
            for a, atom in enumerate(atoms):
                if atom['adm0'] == c and a not in owner:
                    owner[a] = best
    claim = {a: o for a, o in owner.items() if o >= 3}
    reticle = {t[0]: (t[1], t[2]) for t in st['targets']}
    for k in keys:
        if any(o == slot[k] for o in claim.values()):
            continue
        cand = sorted(((frac[a][slot[k]], a) for a in frac if a not in claim and frac[a][slot[k]] > 0.03), reverse=True)
        if k in reticle:
            pt = Point(reticle[k][1], reticle[k][0])
            near = [int(i) for i in tree.query(pt.buffer(0.3)) if geoms[i].distance(pt) < 0.3 and int(i) not in claim]
            near.sort(key=lambda i: geoms[i].distance(pt))
            if near:
                cand = [(1.0, near[0])] + cand
        if cand:
            owner[cand[0][1]] = slot[k]
            claim[cand[0][1]] = slot[k]
    for k in keys:
        if k not in reticle:
            continue
        pt = Point(reticle[k][1], reticle[k][0])
        for i in tree.query(pt, predicate='intersects'):
            if int(i) not in claim:
                owner[int(i)] = slot[k]
                claim[int(i)] = slot[k]
    # Two targets that fall in one province share it, cut along the original regions' outlines.
    splits = {}
    for k in keys:
        if any(o == slot[k] for o in owner.values()) or any(slot[k] in v for v in splits.values()):
            continue
        best = max(((frac[a][slot[k]], a) for a in frac if frac[a][slot[k]] > 0.03), default=None)
        if best is None and k in reticle:
            pt = Point(reticle[k][1], reticle[k][0])
            hit = [int(i) for i in tree.query(pt, predicate='intersects')]
            best = (1.0, hit[0]) if hit else None
        if best is None:
            continue
        a = best[1]
        splits[a] = sorted(set(splits.get(a, [owner.get(a, 0)])) - {0} | {slot[k]})
        owner[a] = slot[k]
    res = finish(world, owner, keys, bounds, splits, rings_by, slot)
    res['report']['owner'] = {atoms[a]['name'] + ' (' + atoms[a]['adm0'] + ')': o for a, o in owner.items() if o}
    return res


def raster_world(world, grid, bounds):
    """Province index (1 + atom, nearest province where none covers) and land mask on a grid."""
    atoms, geoms = world.atoms, world.geoms
    bbox = box(*bounds)
    idx = sorted(world.tree.query(bbox, predicate='intersects'), key=lambda i: -atoms[i]['area'])
    img = Image.new('I', (grid.cols, grid.rows), 0)
    d = ImageDraw.Draw(img)
    for i in idx:
        g = geoms[i]
        for part in (g.geoms if hasattr(g, 'geoms') else [g]):
            if part.geom_type == 'Polygon' and not part.is_empty:
                d.polygon(grid.px(part.exterior.coords), fill=int(i) + 1)
    A = np.asarray(img, np.int32)
    lidx = world.land_tree.query(bbox, predicate='intersects')
    L = land_raster(grid, [world.land_parts[i] for i in lidx])
    miss = A == 0
    if miss.any() and not miss.all():
        near = ndimage.distance_transform_edt(miss, return_distances=False, return_indices=True)
        A = A[near[0], near[1]]
    return A, L


REACH = 24.0


def finish(world, owner, keys, bounds, splits=None, rings_by=None, slot=None):
    # The picture has to reach the far edge of every province a side holds, or its edge shows as a cut.
    lo0, la0, lo1, la1 = bounds
    limit = (lo0 - REACH, la0 - REACH, lo1 + REACH, la1 + REACH)
    for a in list(owner):
        if not owner[a]:
            continue
        gb = world.geoms[a].bounds
        if gb[0] < limit[0] or gb[1] < limit[1] or gb[2] > limit[2] or gb[3] > limit[3]:
            owner[a] = 0
            continue
        lo0, la0, lo1, la1 = min(lo0, gb[0]), min(la0, gb[1]), max(lo1, gb[2]), max(la1, gb[3])
    bounds = (lo0 - 0.3, la0 - 0.3, lo1 + 0.3, la1 + 0.3)
    grid = Grid(bounds)
    A, L = raster_world(world, grid, bounds)
    nlab = 3 + len(keys)
    amap = np.zeros(len(world.atoms) + 1, np.int16)
    for a, o in owner.items():
        amap[a + 1] = o
    R = amap[A]
    for a, slots in (splits or {}).items():
        orig = np.zeros(R.shape, np.int16)
        for lay, val in (('G', 1), ('N', 2)):
            orig[ring_raster(grid, rings_by.get(lay, []))] = val
        for k, sl in slot.items():
            orig[ring_raster(grid, rings_by.get('T%d' % k, []))] = sl
        am = A == a + 1
        ys, xs = np.nonzero(am)
        if len(ys) == 0:
            continue
        pad = 60
        y0, y1 = max(0, ys.min() - pad), min(R.shape[0], ys.max() + pad)
        x0, x1 = max(0, xs.min() - pad), min(R.shape[1], xs.max() + pad)
        seeds = np.where(am & np.isin(orig, slots), orig, 0).astype(np.int16)[y0:y1, x0:x1]
        # The border is bent by a smooth, fixed warp so it does not read as a straight cut.
        rs = np.random.RandomState(a)
        warp = [ndimage.gaussian_filter(rs.randn(*seeds.shape), 24) for _ in range(2)]
        scale = 30.0 / max(1e-6, max(np.abs(w).max() for w in warp))
        yy, xx = np.mgrid[0:seeds.shape[0], 0:seeds.shape[1]]
        wseeds = ndimage.map_coordinates(seeds, [yy + warp[0] * scale, xx + warp[1] * scale], order=0, mode='nearest')
        have = seeds > 0
        if have.any():
            near = ndimage.distance_transform_edt(wseeds == 0, return_distances=False, return_indices=True)
            fill = wseeds[near[0], near[1]]
            sub = R[y0:y1, x0:x1]
            asub = am[y0:y1, x0:x1]
            sub[asub] = fill[asub]
    R = tidy(grid, R, L, sea_mask(grid, L))
    Lf = L.astype(np.float32)
    denom = ndimage.gaussian_filter(Lf, SMOOTH) + 1e-6
    fields = np.stack([ndimage.gaussian_filter((R == k).astype(np.float32) * Lf, SMOOTH) / denom for k in range(nlab)])
    S = np.argmax(fields, 0)
    if L.any() and not L.all():
        near = ndimage.distance_transform_edt(~L, return_distances=False, return_indices=True)
        S = S[near[0], near[1]]
    bb = box(*bounds)
    lidx = world.land_tree.query(bb, predicate='intersects')
    land_clip = unary_union([world.land_parts[i].intersection(bb) for i in lidx])
    rings = []
    counts = {}
    for k in range(1, nlab):
        m = S == k
        if not m.any():
            continue
        g = clean(mask_polygons(grid, m).intersection(land_clip), keep_all=(k >= 3))
        if g is None or g.is_empty:
            continue
        name = 'G' if k == 1 else 'N' if k == 2 else 'T%d' % keys[k - 3]
        n = 0
        for part in g.geoms:
            part = part.simplify(0.008)
            if part.is_empty or part.geom_type != 'Polygon':
                continue
            for r in [part.exterior] + list(part.interiors):
                c = np.asarray(r.coords)[:-1]
                if len(c) >= 3:
                    rings.append((name, [(la, lo) for lo, la in c]))
                    n += 1
        counts[name] = n
    return dict(rings=rings, report=dict(counts=counts))


def sea_mask(grid, L):
    """Water that is open sea or a large lake, as opposed to small lakes inside a country."""
    from scipy.ndimage import label as cc
    comp, n = cc(~L)
    if n == 0:
        return np.zeros_like(L)
    cell_km2 = (CELL * KM) ** 2 * grid.weight
    area = ndimage.sum(cell_km2, comp, range(1, n + 1))
    edge = set(np.unique(np.concatenate([comp[0], comp[-1], comp[:, 0], comp[:, -1]])).tolist())
    big = [c for c in range(1, n + 1) if area[c - 1] >= 500000.0 or c in edge]
    return np.isin(comp, big)


def tidy(grid, R, L, SEA):
    from scipy.ndimage import label as cc, binary_dilation
    st4 = np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], bool)
    R = R.copy()
    cell_km2 = (CELL * KM) ** 2 * grid.weight
    for _ in range(2):
        for val in (0, 1, 2):
            comp, n = cc((R == val) & L if val == 0 else (R == val), structure=st4)
            if n == 0:
                continue
            area = ndimage.sum(cell_km2, comp, range(1, n + 1))
            objs = ndimage.find_objects(comp)
            for c in range(1, n + 1):
                if area[c - 1] >= (200000.0 if val == 0 else 12000.0):
                    continue
                sl = tuple(slice(max(0, s.start - 4), s.stop + 4) for s in objs[c - 1])
                m = comp[sl] == c
                ring = binary_dilation(m, st4, iterations=2) & ~m
                Lsub = L[sl]
                Rsub = R[sl]
                if val == 0:
                    if (ring & SEA[sl]).any():
                        continue
                    labs = Rsub[ring & Lsub]
                    if len(labs) == 0:
                        continue
                    vals, cnt = np.unique(labs, return_counts=True)
                    top = vals[np.argmax(cnt)]
                    if top != 0 and top < 3:
                        Rsub[m] = top
                    continue
                labs = Rsub[ring]
                if len(labs) == 0:
                    continue
                vals, cnt = np.unique(labs, return_counts=True)
                top = vals[np.argmax(cnt)]
                if top != val and top < 3 and cnt.max() >= 0.85 * len(labs):
                    Rsub[m] = top
    return R


def mask_polygons(grid, m):
    pad = np.pad(m.astype(np.float32), 1)
    polys = []
    for c in measure.find_contours(pad, 0.5):
        c = c - 1
        if len(c) < 4:
            continue
        xy = [(grid.lo0 + (x + 0.5) * CELL, grid.la1 - (y + 0.5) * CELL) for y, x in c]
        pg = Polygon(xy).buffer(0)
        if not pg.is_empty:
            polys.append(pg)
    acc = None
    for pg in sorted(polys, key=lambda g: -g.area):
        acc = pg if acc is None else acc.symmetric_difference(pg)
    return acc if acc is not None else Polygon()


def clean(g, keep_all=False):
    """Drops specks, thin strips and small holes; coasts are kept to within a few kilometres."""
    parts = []
    for part in (g.geoms if hasattr(g, 'geoms') else [g]):
        if part.geom_type != 'Polygon' or part.is_empty:
            continue
        holes = [h for h in part.interiors if km2_of(Polygon(h)) >= HOLE_KM2 and Polygon(h).area * 2 / Polygon(h).length >= 0.3]
        poly = Polygon(part.exterior, holes)
        opened = poly.buffer(-OPEN, join_style=2).buffer(OPEN, join_style=2)
        if opened.is_empty:
            continue
        for q in (opened.geoms if hasattr(opened, 'geoms') else [opened]):
            if q.geom_type != 'Polygon' or km2_of(q) < (PART_T_KM2 if keep_all else PART_KM2):
                continue
            if q.buffer(-THIN, join_style=2).is_empty:
                continue
            holes = [h for h in q.interiors if km2_of(Polygon(h)) >= HOLE_KM2 and Polygon(h).area * 2 / Polygon(h).length >= 0.3]
            parts.append(Polygon(q.exterior, holes))
    if not parts:
        return None
    merged = unary_union(parts)
    return merged if merged.geom_type == 'MultiPolygon' else MultiPolygon([merged])


if __name__ == '__main__':
    main()
