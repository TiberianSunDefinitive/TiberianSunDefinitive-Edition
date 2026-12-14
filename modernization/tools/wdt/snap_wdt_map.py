#!/usr/bin/env python3
"""
Rebuilds Shell\\WDTMAP_V2.TXT so the World Domination Tour territories follow the coast.

extract_wdt_map.py traced the original 640x400 click maps through one fitted projection per
continent. The click maps are stylised blobs, so the traced rings overran the sea in places and
stopped well inland in others (North America's Pacific coast ended 300-400 km short). This tool
keeps each territory's inland borders and reticle, and on a lat/lon raster:

1. cuts every territory to the 1:10m land (Natural Earth land, lakes of scale rank 7 or lower cut
   out, the land EARTHVEC.BIN draws);
2. grows the territories into the land that lies between them and the sea: a land cell joins when
   it is within GROW km of a territory, the territory and the nearest water lie on opposite sides
   of it, and the two distances add up to no more than GROW km; thin strips under SLIVER km and
   holes closed in by the territories and the water join too;
3. adds islands of up to ISLAND_KM2 within ISLAND_GAP km of a territory;
4. gives every new cell to the nearest original territory;
5. traces the result, cuts it to the exact land outline and simplifies it as one coverage, so
   neighbours share their borders exactly (the screen fills all rings of a side even-odd).

It also builds the East Asia theatre of the Red Alert 2 tour (names from the C&C wiki's
World Domination Tour page) from Natural Earth provinces, see ASIA below, through the same steps,
and then straightens its inland borders into few long edges like the other two theatres' (angular(),
--asia-angular; coasts and islands are left as they are).

Usage:
    py -I snap_wdt_map.py <source WDTMAP_V2.TXT> <out WDTMAP_V2.TXT> [--report report.json]
                          [--asia-angular off|half|full]

Needs numpy, scipy, scikit-image, shapely 2.1 or later and pyshp (TERRITORY_PYLIB as for the
territory tools) and the Natural Earth files of modernization/tools/naturalearth10m.
"""
import argparse
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'territories'))
from tcommon import *          # noqa: E402,F401  (sets up TERRITORY_PYLIB)
import natural                 # noqa: E402
import numpy as np             # noqa: E402
from PIL import Image, ImageDraw   # noqa: E402
from scipy import ndimage      # noqa: E402
from skimage import measure    # noqa: E402
import shapely                 # noqa: E402
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box   # noqa: E402
from shapely.ops import unary_union   # noqa: E402

RES = 0.025            # degrees per raster cell
KM = 111.32            # km per degree of latitude
WATER_KM2 = 5000.0     # smaller lakes count as land
OCEAN_KM2 = 100000.0   # water the territories grow toward: the open sea and bodies at least this large
SIMPLIFY = 0.02        # degrees; about 2 px at the closest zoom of the tour screen
MIN_PART_KM2 = 30.0    # smaller pieces of a territory are dropped
MIN_HOLE_KM2 = 300.0   # smaller holes are filled

# Continent settings: how far territories may grow toward the sea (km; zones of lon0, lon1, lat0,
# lat1, km override the default), and the island rule. North America needs no Pacific grow zone or
# forced strip since extract_wdt_map.py georeferences its click map from the tour movie's frame.
CONTINENTS = {
    'NorthAmerica': dict(grow=160.0, zones=[], sliver=45.0, island_km2=60000.0, island_gap=40.0, force=[]),
    'Europe': dict(grow=250.0, zones=[(28.0, 60.0, 58.0, 80.0, 120.0), (40.0, 60.0, 30.0, 46.0, 60.0)], sliver=45.0, island_km2=60000.0, island_gap=40.0, force=[]),
    'Asia': dict(grow=40.0, zones=[], sliver=20.0, island_km2=0.0, island_gap=0.0, force=[]),
}

# East Asia, as the Red Alert 2 tour listed it (C&C wiki, "World Domination Tour", Red Alert 2,
# East Asia). Each territory is a set of Natural Earth admin-1 provinces (country code, province
# name); a province split between two territories names a longitude cut. Provinces the list does
# not name go to a neighbour.
ASIA = [
    ('Xinjiang', [('CHN', 'Xinjiang')]),
    ('Gansu', [('CHN', 'Gansu'), ('CHN', 'Ningxia')]),
    ('Nei Mongol', [('CHN', 'Inner Mongol')]),
    ('Heilongjiang', [('CHN', 'Heilongjiang')]),
    ('Jilin', [('CHN', 'Jilin')]),
    ('Liaoning', [('CHN', 'Liaoning')]),
    ('Republic of Korea', [('KOR', '*'), ('PRK', '*')]),
    ('Japan', [('JPN', 'Hokkaidō'), ('JPN', 'Aomori'), ('JPN', 'Iwate'), ('JPN', 'Miyagi'), ('JPN', 'Akita'),
               ('JPN', 'Yamagata'), ('JPN', 'Fukushima'), ('JPN', 'Ibaraki'), ('JPN', 'Tochigi'), ('JPN', 'Gunma'),
               ('JPN', 'Saitama'), ('JPN', 'Chiba'), ('JPN', 'Tokyo'), ('JPN', 'Kanagawa'), ('JPN', 'Niigata'),
               ('JPN', 'Toyama'), ('JPN', 'Ishikawa'), ('JPN', 'Fukui'), ('JPN', 'Yamanashi'), ('JPN', 'Nagano'),
               ('JPN', 'Gifu'), ('JPN', 'Shizuoka'), ('JPN', 'Aichi')]),
    ('Japan Islands', [('JPN', '*')]),
    ('Eastern Tibet', [('CHN', 'Xizang', 92.5, None)]),
    ('Xizang', [('CHN', 'Xizang', None, 92.5)]),
    ('Qinghai', [('CHN', 'Qinghai')]),
    ('Yunnan', [('CHN', 'Yunnan')]),
    ('Sichuan', [('CHN', 'Sichuan'), ('CHN', 'Chongqing')]),
    ('Shaanxi', [('CHN', 'Shaanxi')]),
    ('Shanxi', [('CHN', 'Shanxi')]),
    ('Hebei', [('CHN', 'Hebei'), ('CHN', 'Beijing'), ('CHN', 'Tianjin')]),
    ('Henan', [('CHN', 'Henan')]),
    ('Shandong', [('CHN', 'Shandong')]),
    ('Jiangsu', [('CHN', 'Jiangsu'), ('CHN', 'Shanghai')]),
    ('Nanjing', [('CHN', 'Anhui'), ('CHN', 'Jiangxi')]),
    ('Hubei', [('CHN', 'Hubei')]),
    ('Hunan', [('CHN', 'Hunan')]),
    ('Guangxi', [('CHN', 'Guangxi')]),
    ('Guangdong', [('CHN', 'Guangdong'), ('HKG', '*'), ('MAC', '*')]),
    ('Taiwan', [('TWN', '*')]),
    ('South China Sea', [('CHN', 'Fujian'), ('CHN', 'Zhejiang')]),
    ('Hainan', [('CHN', 'Hainan')]),
    ('Philippines', [('PHL', '*')]),
    ('Guizhou', [('CHN', 'Guizhou')]),
]
ASIA_FAR_KM = 300.0    # parts of a territory farther than this from its largest part are left out
ASIA_MIN_KM2 = 25.0    # and parts smaller than this

# The East Asia theatre comes from real province borders, which wind; North America and Europe were drawn as
# stylised polygons with long straight edges. angular() redraws the inland borders of East Asia in that style,
# at a Douglas-Peucker tolerance in km: 'full' gives East Asia the median edge length relative to territory size
# that North America has, 'half' lies halfway between the province borders and that (see --asia-angular).
ASIA_ANGULAR_KM = {'off': 0.0, 'half': 13.0, 'full': 47.0, 'blunt': 47.0}
# 'blunt': 'full', then no corner inside a border turns by more than BLUNT_TURN degrees: the
# sharpest corner is dropped, or else cut off by a short edge (BLUNT_CUT of the shorter edge beside it, at least
# BLUNT_MIN_KM), as long as the arc still passes every check of angular(); repeated until none is left or none can go.
BLUNT_TURN = 90.0
BLUNT_CUT = 0.35
BLUNT_MIN_KM = 15.0
ANGULAR_PROBE = 0.03           # degrees: probe beside a segment to tell land beyond it from water
ANGULAR_MIN_INLAND_KM = 30.0   # shorter inland runs between coast runs are coast (river mouths, estuaries)
ANGULAR_RETICLE_KM = 60.0      # a border keeps at least this far from a reticle (or as far as it was)
ANGULAR_WATER_KM2 = 2.0        # a straightened inland border may move no more water than this to or from a territory


def read_wdt(path):
    ter = {}
    head = []
    for ln in open(path):
        w = ln.split()
        if not w:
            continue
        if w[0].startswith('#'):
            head.append(ln.rstrip('\n'))
            continue
        key = (w[1], int(w[2]))
        if w[0] == 'territory':
            ter.setdefault(key, dict(lat=0.0, lon=0.0, rings=[]))
            ter[key]['lat'], ter[key]['lon'] = float(w[3]), float(w[4])
        elif w[0] == 'ring':
            ter.setdefault(key, dict(lat=0.0, lon=0.0, rings=[]))
            ter[key]['rings'].append(np.array([float(x) for x in w[3:]]).reshape(-1, 2))
    return ter, head


def geo_to_shape(rings):
    """Even-odd rings (lat, lon) to a shapely geometry in (lon, lat)."""
    g = None
    for r in rings:
        p = Polygon([(lo, la) for la, lo in r]).buffer(0)
        g = p if g is None else g.symmetric_difference(p)
    return g if g is not None else Polygon()


class Grid:
    def __init__(self, lat0, lat1, lon0, lon1):
        self.lat1 = lat1
        self.lon0 = lon0
        self.h = int(math.ceil((lat1 - lat0) / RES))
        self.w = int(math.ceil((lon1 - lon0) / RES))
        mid = math.radians((lat0 + lat1) / 2.0)
        self.sampling = (RES * KM, RES * KM * math.cos(mid))
        lats = lat1 - (np.arange(self.h) + 0.5) * RES
        self.cell_km2 = (RES * KM) ** 2 * np.cos(np.radians(lats))[:, None] * np.ones((1, self.w))

    def xy(self, lon, lat):
        return ((lon - self.lon0) / RES, (self.lat1 - lat) / RES)

    def paint(self, geom, img=None, value=1):
        """Rasterises a shapely (lon, lat) geometry; holes are cut out."""
        if img is None:
            img = Image.new('L', (self.w, self.h), 0)
        d = ImageDraw.Draw(img)
        polys = [geom] if isinstance(geom, Polygon) else list(getattr(geom, 'geoms', []))
        for p in polys:
            if not isinstance(p, Polygon) or p.is_empty:
                continue
            d.polygon([self.xy(x, y) for x, y in p.exterior.coords], fill=value)
            for hole in p.interiors:
                d.polygon([self.xy(x, y) for x, y in hole.coords], fill=0)
        return img


def land_for(land, bounds):
    lon0, lat0, lon1, lat1 = bounds
    return shapely.clip_by_rect(land, lon0, lat0, lon1, lat1)


def fill_small_holes(geom, km2):
    out = []
    polys = [geom] if isinstance(geom, Polygon) else list(getattr(geom, 'geoms', []))
    for p in polys:
        if not isinstance(p, Polygon) or p.is_empty:
            continue
        holes = []
        for h in p.interiors:
            hp = Polygon(h)
            lat = hp.centroid.y
            if hp.area * KM * KM * math.cos(math.radians(lat)) >= km2:
                holes.append(h)
        out.append(Polygon(p.exterior, holes))
    return unary_union(out)


def snap(name, shapes, centres, land_all, cfg, report):
    """shapes: list of 30 shapely geometries (lon, lat). Returns 30 geometries."""
    allb = unary_union([s for s in shapes if not s.is_empty]).bounds
    pad = max([cfg['grow']] + [z[4] for z in cfg['zones']]) / KM + 3.0
    lon0, lat0, lon1, lat1 = allb[0] - pad * 2, allb[1] - pad, allb[2] + pad * 2, allb[3] + pad
    grid = Grid(lat0, lat1, lon0, lon1)
    land_geom = fill_small_holes(land_for(land_all, (lon0, lat0, lon1, lat1)), WATER_KM2)
    land = np.array(grid.paint(land_geom)) > 0

    lab = np.zeros((grid.h, grid.w), np.int32)
    for i, s in enumerate(shapes):
        m = np.array(grid.paint(s)) > 0
        lab[(lab == 0) & m] = i + 1
    orig = lab.copy()

    water = ~land
    wl, nw = ndimage.label(water)
    wsize = ndimage.sum(grid.cell_km2, wl, index=np.arange(nw + 1))
    wedge = np.zeros(nw + 1, bool)
    for edge in (wl[0, :], wl[-1, :], wl[:, 0], wl[:, -1]):
        wedge[np.unique(edge)] = True
    is_ocean = (wsize >= OCEAN_KM2) | wedge
    is_ocean[0] = False
    ocean = is_ocean[wl]
    U = (lab > 0) & land
    lab[~U] = 0

    d_u, idx_u = ndimage.distance_transform_edt(~U, sampling=grid.sampling, return_indices=True)
    d_w, idx_w = ndimage.distance_transform_edt(~ocean, sampling=grid.sampling, return_indices=True)
    rows, cols = np.indices(lab.shape)
    ay = (idx_u[0] - rows) * grid.sampling[0]
    ax = (idx_u[1] - cols) * grid.sampling[1]
    by = (idx_w[0] - rows) * grid.sampling[0]
    bx = (idx_w[1] - cols) * grid.sampling[1]
    norm = np.hypot(ay, ax) * np.hypot(by, bx)
    cosang = np.where(norm > 0, (ay * by + ax * bx) / np.maximum(norm, 1e-9), 1.0)

    comps, ncomp = ndimage.label(land, structure=np.ones((3, 3)))
    touching = np.zeros(ncomp + 1, bool)
    touching[np.unique(comps[U])] = True
    touching[0] = False
    mainland = touching[comps]
    border = np.zeros(ncomp + 1, bool)
    for edge in (comps[0, :], comps[-1, :], comps[:, 0], comps[:, -1]):
        border[np.unique(edge)] = True

    grow = np.full(lab.shape, cfg['grow'])
    lats = grid.lat1 - (np.arange(grid.h) + 0.5) * RES
    lons = grid.lon0 + (np.arange(grid.w) + 0.5) * RES
    for lo0, lo1, la0, la1, km in cfg['zones']:
        zr = (lats >= la0) & (lats <= la1)
        zc = (lons >= lo0) & (lons <= lo1)
        grow[np.ix_(zr, zc)] = km
    cand = land & ~U & mainland & (d_u <= grow) & (d_u + d_w <= grow) & (cosang <= -0.5)
    # Thin teeth where the nearest water flips between two shores are left out.
    cand = ndimage.binary_opening(cand, structure=np.ones((3, 3)), iterations=2)
    sliver = land & ~U & mainland & (d_u + d_w <= cfg['sliver'])
    for lo0, lo1, la0, la1 in cfg['force']:
        zr = (lats >= la0) & (lats <= la1)
        zc = (lons >= lo0) & (lons <= lo1)
        zone = np.zeros(lab.shape, bool)
        zone[np.ix_(zr, zc)] = True
        sliver |= zone & land & ~U & mainland & (d_u <= grow)
    covered = U | cand | sliver
    # Notches narrower than about 40 km between grown ground close up.
    covered |= ndimage.binary_closing(covered, structure=np.ones((3, 3)), iterations=8) & land & mainland
    # Land the grown territories and the water close in.
    enclosed = ndimage.binary_fill_holes(covered | water) & land & ~covered & mainland
    sizes = ndimage.sum(grid.cell_km2, comps, index=np.arange(ncomp + 1))
    enclosed_lab, nenc = ndimage.label(enclosed)
    if nenc:
        enc_sizes = ndimage.sum(grid.cell_km2, enclosed_lab, index=np.arange(nenc + 1))
        near = ndimage.binary_dilation(covered, structure=np.ones((3, 3)))
        touches = np.zeros(nenc + 1, bool)
        touches[np.unique(enclosed_lab[near & enclosed])] = True
        keep = (enc_sizes <= 20000.0) & touches
        keep[0] = False
        covered |= keep[enclosed_lab]

    added_islands = 0
    if cfg['island_km2'] > 0:
        d_c = ndimage.distance_transform_edt(~covered, sampling=grid.sampling)
        near = ndimage.minimum(d_c, comps, index=np.arange(ncomp + 1))
        small = (sizes <= cfg['island_km2']) & (near <= cfg['island_gap']) & ~border
        small[0] = False
        isl = small[comps] & ~covered
        added_islands = len(np.unique(comps[isl]))
        covered |= isl

    out = np.where(U, lab, 0)
    new = covered & ~U
    out[new] = lab[idx_u[0][new], idx_u[1][new]]

    # Stray pieces of a territory join the neighbour that surrounds them.
    for _ in range(2):
        for t in range(1, 31):
            m = out == t
            if not m.any():
                continue
            cl, n = ndimage.label(m, structure=np.ones((3, 3)))
            if n <= 1:
                continue
            area = ndimage.sum(grid.cell_km2, cl, index=np.arange(n + 1))
            big = int(np.argmax(area[1:]) + 1)
            for k in range(1, n + 1):
                if k == big or area[k] >= 3000.0:
                    continue
                piece = cl == k
                ringm = ndimage.binary_dilation(piece, structure=np.ones((3, 3))) & ~piece
                nb = out[ringm]
                nb = nb[(nb > 0) & (nb != t)]
                if nb.size:
                    out[piece] = np.bincount(nb).argmax()
                elif not np.all(np.isin(np.unique(comps[piece]), np.unique(comps[piece & (comps > 0)]))) or (comps[piece] == 0).any() or np.count_nonzero(np.isin(comps, np.unique(comps[piece]))) > np.count_nonzero(piece) * 1.05:
                    # A stray piece of a larger landmass with no neighbour is dropped; a whole island stays.
                    out[piece] = 0

    # Carry each territory a few cells into the water, so cutting to the exact land outline
    # leaves no gap along the coast.
    d_o, idx_o = ndimage.distance_transform_edt(out == 0, return_indices=True)
    band = (out == 0) & water & (d_o <= 3.0)
    ext = out.copy()
    ext[band] = out[idx_o[0][band], idx_o[1][band]]

    polys = []
    for t in range(1, 31):
        m = np.pad(ext == t, 1)
        g = None
        for c in measure.find_contours(m.astype(np.uint8), 0.5):
            if len(c) < 4:
                continue
            lat = grid.lat1 - (c[:, 0] - 1 + 0.5) * RES
            lon = grid.lon0 + (c[:, 1] - 1 + 0.5) * RES
            p = Polygon(np.stack([lon, lat], 1)).buffer(0)
            g = p if g is None else g.symmetric_difference(p)
        polys.append(g if g is not None else Polygon())

    # One coverage: no overlaps, then cut to the land and simplified together.
    clean = []
    taken = None
    for g in polys:
        g = g.buffer(0)
        if taken is not None:
            g = g.difference(taken)
        clean.append(g)
        taken = g if taken is None else taken.union(g)
    clipped = [shapely.make_valid(g.intersection(land_geom)) for g in clean]
    clipped = [unary_union([p for p in getattr(g, 'geoms', [g]) if isinstance(p, (Polygon, MultiPolygon))]) for g in clipped]
    simple = list(shapely.coverage_simplify(np.array(clipped, dtype=object), SIMPLIFY))
    simple = [tidy(shapely.make_valid(g)) for g in simple]

    rep = dict(continent=name, cells=[grid.h, grid.w], islands_added=added_islands, territories=[])
    result = []
    for i, g in enumerate(simple):
        parts = [p for p in getattr(g, 'geoms', [g]) if isinstance(p, Polygon) and not p.is_empty]
        g = MultiPolygon(parts) if len(parts) != 1 else parts[0]
        lat, lon = centres[i]
        from shapely.geometry import Point
        if not g.is_empty and not g.buffer(0.05).contains(Point(lon, lat)):
            rp = g.representative_point()
            lat, lon = rp.y, rp.x
            moved = True
        else:
            moved = False
        a0 = float(ndimage.sum(grid.cell_km2, orig == i + 1))
        a1 = float(ndimage.sum(grid.cell_km2, out == i + 1))
        rep['territories'].append(dict(index=i, area_before_km2=round(a0), area_after_km2=round(a1),
                                       parts=len(parts), reticle_moved=moved))
        result.append((g, lat, lon))
    rep['coverage_valid'] = bool(shapely.coverage_is_valid(np.array([r[0] for r in result], dtype=object)))
    report.append(rep)
    return result


def km2(p):
    return abs(p.area) * KM * KM * math.cos(math.radians(p.centroid.y))


def tidy(g):
    """Drops specks and fills pinholes left by the cut to the land outline."""
    out = []
    for p in getattr(g, 'geoms', [g]):
        if not isinstance(p, Polygon) or p.is_empty or km2(p) < MIN_PART_KM2:
            continue
        holes = [h for h in p.interiors if km2(Polygon(h)) >= MIN_HOLE_KM2]
        out.append(Polygon(p.exterior, holes))
    if not out:
        return Polygon()
    return out[0] if len(out) == 1 else MultiPolygon(out)


def asia_shapes(atoms):
    shapes = []
    for name, picks in ASIA:
        parts = []
        for pick in picks:
            adm0, pname = pick[0], pick[1]
            for a in atoms:
                if a['adm0'] != adm0:
                    continue
                if pname != '*' and a['name'] != pname:
                    continue
                g = a['geom']
                if len(pick) > 2:
                    lo = pick[2] if pick[2] is not None else -180.0
                    hi = pick[3] if pick[3] is not None else 180.0
                    g = shapely.clip_by_rect(g, lo, -90.0, hi, 90.0)
                parts.append(g)
        shapes.append(unary_union(parts) if parts else Polygon())
    # 'Japan Islands' takes the prefectures 'Japan' does not.
    shapes[8] = shapes[8].difference(shapes[7])
    out = []
    for g in shapes:
        polys = [p for p in getattr(g, 'geoms', [g]) if isinstance(p, Polygon)]
        polys = [p for p in polys if p.area * KM * KM * math.cos(math.radians(p.centroid.y)) >= ASIA_MIN_KM2]
        if not polys:
            out.append(Polygon())
            continue
        big = max(polys, key=lambda p: p.area)
        lat = math.radians(big.centroid.y)
        keep = [p for p in polys if p.distance(big) * KM * math.cos(lat) <= ASIA_FAR_KM]
        out.append(unary_union(keep))
    return out


def theatre_land(result, land_all):
    """1:10m land around a theatre, with its lakes: a border along any water is a coast."""
    lon0, lat0, lon1, lat1 = unary_union([r[0] for r in result if not r[0].is_empty]).bounds
    return land_for(land_all, (lon0 - 2.0, lat0 - 2.0, lon1 + 2.0, lat1 + 2.0))


def _parts(g):
    return [p for p in getattr(g, 'geoms', [g]) if isinstance(p, Polygon) and not p.is_empty]


def _seg(a, b):
    return (a, b) if a <= b else (b, a)


def _km(a, b):
    c = math.cos(math.radians((a[1] + b[1]) / 2.0))
    return math.hypot((b[0] - a[0]) * c, b[1] - a[1]) * KM


def _dp(pts, tol_km):
    """Douglas-Peucker on a (lon, lat) polyline in km on a local plane; the ends stay."""
    if len(pts) <= 2 or tol_km <= 0.0:
        return list(pts)
    c = math.cos(math.radians(sum(p[1] for p in pts) / len(pts)))
    xy = np.array([(p[0] * c * KM, p[1] * KM) for p in pts])
    keep = np.zeros(len(pts), bool)
    keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]
    while stack:
        i, j = stack.pop()
        if j <= i + 1:
            continue
        d = xy[j] - xy[i]
        length = math.hypot(d[0], d[1])
        rel = xy[i + 1:j] - xy[i]
        dist = np.hypot(rel[:, 0], rel[:, 1]) if length == 0.0 else np.abs(rel[:, 0] * d[1] - rel[:, 1] * d[0]) / length
        m = int(np.argmax(dist))
        if dist[m] > tol_km:
            keep[i + 1 + m] = True
            stack.append((i, i + 1 + m))
            stack.append((i + 1 + m, j))
    return [p for p, k in zip(pts, keep) if k]


def _ring_runs(labels):
    """Cyclic runs of equal labels as (start, length)."""
    n = len(labels)
    if all(l == labels[0] for l in labels):
        return [(0, n)]
    s = 0
    while labels[s - 1] == labels[s]:
        s += 1
    out = []
    i = 0
    while i < n:
        j = i
        while j < n and labels[(s + j) % n] == labels[(s + i) % n]:
            j += 1
        out.append(((s + i) % n, j - i))
        i = j
    return out


def _turn(a, b, c):
    """Direction change at b in degrees (0 = straight on), on a local km plane."""
    cl = math.cos(math.radians(b[1]))
    u = ((b[0] - a[0]) * cl, b[1] - a[1])
    v = ((c[0] - b[0]) * cl, c[1] - b[1])
    nu, nv = math.hypot(*u), math.hypot(*v)
    if nu == 0 or nv == 0:
        return 0.0
    return math.degrees(math.acos(max(-1.0, min(1.0, (u[0] * v[0] + u[1] * v[1]) / (nu * nv)))))


def angular(result, land_geom, tol_km, report, blunt=0.0):
    """Redraws the inland borders of a theatre as few long straight edges, as the original click maps drew
    North America and Europe. Coasts and islands stay exactly as they are.

    result: [(geometry, lat, lon)] of one theatre, a valid coverage. land_geom: the land it was cut to.
    Every boundary segment is shared (two territories), inland (land outside the theatre beyond it) or coast
    (water beyond it; inland runs under ANGULAR_MIN_INLAND_KM among coast count as coast). The shared and
    inland segments are cut into arcs at every point where the neighbour or the kind changes, so the points
    where three territories meet and where a border reaches the coast stay. Each arc is simplified once by
    Douglas-Peucker at tol_km, for both territories it divides; an arc that would then cross another line,
    pass over another ring, an island or a reticle, come within ANGULAR_RETICLE_KM of a reticle, or (a border
    with land outside the theatre) move more than ANGULAR_WATER_KM2 of water keeps half the tolerance, down to
    its original shape.
    """
    if tol_km <= 0.0:
        return result
    shapely.prepare(land_geom)
    terr = []      # per territory: list of polygons, each a list of rings (lists of (lon, lat))
    for g, lat, lon in result:
        terr.append([[list(p.exterior.coords)[:-1]] + [list(h.coords)[:-1] for h in p.interiors] for p in _parts(g)])
    owner = {}
    for t, polys in enumerate(terr):
        for rings in polys:
            for r in rings:
                for i in range(len(r)):
                    owner.setdefault(_seg(r[i], r[(i + 1) % len(r)]), set()).add(t)

    # Kinds of segment, per ring.
    labels = {}
    for t, polys in enumerate(terr):
        g = result[t][0]
        shapely.prepare(g)
        for pi, rings in enumerate(polys):
            for ri, r in enumerate(rings):
                n = len(r)
                lab = []
                for i in range(n):
                    a, b = r[i], r[(i + 1) % n]
                    other = owner[_seg(a, b)] - {t}
                    if other:
                        o = min(other)
                        lab.append(('shared', min(t, o), max(t, o)))
                        continue
                    mx, my = (a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0
                    dx, dy = b[0] - a[0], b[1] - a[1]
                    ln = math.hypot(dx, dy) or 1.0
                    nx, ny = -dy / ln * ANGULAR_PROBE, dx / ln * ANGULAR_PROBE
                    far = (mx - nx, my - ny) if shapely.contains_xy(g, mx + nx, my + ny) else (mx + nx, my + ny)
                    lab.append(('inland', t) if shapely.contains_xy(land_geom, far[0], far[1]) else ('coast',))
                for start, length in _ring_runs(lab):
                    if lab[start][0] != 'inland':
                        continue
                    if sum(_km(r[(start + k) % n], r[(start + k + 1) % n]) for k in range(length)) < ANGULAR_MIN_INLAND_KM:
                        for k in range(length):
                            lab[(start + k) % n] = ('coast',)
                labels[(t, pi, ri)] = lab

    # Nodes: where the kind or the neighbour changes along any ring. A ring that is one border all round
    # (an enclave) is cut at its least point and the point farthest from it, the same for both sides.
    nodes = set()
    for (t, pi, ri), lab in labels.items():
        r = terr[t][pi][ri]
        for i in range(len(r)):
            if lab[i - 1] != lab[i]:
                nodes.add(r[i])
    for (t, pi, ri), lab in labels.items():
        r = terr[t][pi][ri]
        if lab[0][0] != 'coast' and not any(p in nodes for p in r):
            a = min(r)
            nodes.add(a)
            nodes.add(max(r, key=lambda p: _km(a, p)))

    # Pieces of each ring between nodes; the border pieces are keyed so both sides find the same one.
    pieces = {}    # ring key -> list of (key or None, points)
    arcs = {}      # border key -> points as keyed
    fixed = []     # coast pieces and whole coast rings, for the checks
    key_kind = {}  # border key -> 'shared' or 'inland'
    for (t, pi, ri), lab in labels.items():
        r = terr[t][pi][ri]
        n = len(r)
        cut = [i for i in range(n) if r[i] in nodes]
        if not cut:
            pieces[(t, pi, ri)] = None
            fixed.append(r + [r[0]])
            continue
        out = []
        for k, i in enumerate(cut):
            j = cut[(k + 1) % len(cut)]
            span = (j - i) % n or n
            pts = [r[(i + s) % n] for s in range(span + 1)]
            if lab[i][0] == 'coast':
                out.append((None, pts))
                fixed.append(pts)
            else:
                key = min(tuple(pts), tuple(pts[::-1]))
                arcs.setdefault(key, list(key))
                key_kind[key] = lab[i][0]
                out.append((key, pts))
        pieces[(t, pi, ri)] = out

    reticles = [(lon, lat) for g, lat, lon in result]
    current = dict(arcs)
    boxes = {}

    def bbox(pts):
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        return (min(xs), min(ys), max(xs), max(ys))

    def overlaps(a, b):
        return a[0] <= b[2] and b[0] <= a[2] and a[1] <= b[3] and b[1] <= a[3]

    fixed_lines = [(bbox(p), p) for p in fixed]
    used = []

    def acceptable(key, orig, simple):
        ls = LineString(simple)
        box_ = bbox(orig + simple)
        ok = ls.is_simple
        ends = {simple[0], simple[-1]}
        swept = None
        if ok:
            others = [p for b, p in fixed_lines if overlaps(b, box_)]
            others += [p for k2, p in current.items() if k2 != key and overlaps(boxes.setdefault(k2, bbox(p)), box_)]
            for p in others:
                inter = ls.intersection(LineString(p))
                if inter.is_empty:
                    continue
                pts_ = [inter] if inter.geom_type == 'Point' else list(getattr(inter, 'geoms', []))
                if not all(q.geom_type == 'Point' and (q.x, q.y) in ends for q in pts_):
                    ok = False
                    break
        if ok:
            flat = shapely.get_parts(shapely.get_parts(shapely.make_valid(Polygon(orig + simple[::-1]))))
            swept = unary_union([p for p in flat if isinstance(p, Polygon) and not p.is_empty] or [Polygon()])
            shapely.prepare(swept)
            probe = [q for p in others for q in p if q not in ends and box_[0] <= q[0] <= box_[2] and box_[1] <= q[1] <= box_[3]]
            probe += reticles
            if probe:
                arr = np.array(probe)
                if shapely.contains_xy(swept, arr[:, 0], arr[:, 1]).any():
                    ok = False
        if ok and key_kind[key] == 'inland':
            # A border with land outside the theatre stays on the land: it may not cut across a bay or a river mouth.
            try:
                wet = swept.difference(shapely.clip_by_rect(land_geom, *swept.bounds)) if not swept.is_empty else swept
                ok = wet.is_empty or km2(wet) <= ANGULAR_WATER_KM2
            except shapely.errors.GEOSException:
                ok = False   # an area GEOS cannot cut is not taken on trust
        if ok:
            # A reticle keeps its distance to the border, or ANGULAR_RETICLE_KM at the least.
            for q in reticles:
                d0 = LineString(orig).distance(Point(q)) * KM
                d1 = ls.distance(Point(q)) * KM
                if d1 < min(d0, ANGULAR_RETICLE_KM) - 1e-9:
                    ok = False
                    break
        return ok

    blunted = [0, 0, 0]   # corners dropped, cut off, left
    for key in sorted(arcs, key=lambda k: (-sum(_km(a, b) for a, b in zip(k, k[1:])), k)):
        orig = arcs[key]
        tol = tol_km
        chosen = orig
        for attempt in range(8):
            simple = _dp(orig, tol)
            if len(simple) == len(orig):
                break
            if acceptable(key, orig, simple):
                chosen = simple
                break
            tol /= 2.0
        if blunt > 0.0 and chosen is not orig and len(chosen) > 2:
            pts = list(chosen)
            stuck = set()
            for _ in range(4 * len(pts) + 8):
                worst, wi = blunt, -1
                for i in range(1, len(pts) - 1):
                    if pts[i] in stuck:
                        continue
                    a = _turn(pts[i - 1], pts[i], pts[i + 1])
                    if a > worst:
                        worst, wi = a, i
                if wi < 0:
                    break
                cand = pts[:wi] + pts[wi + 1:]
                if acceptable(key, orig, cand):
                    pts = cand
                    blunted[0] += 1
                    continue
                a, v, c = pts[wi - 1], pts[wi], pts[wi + 1]
                la, lc = _km(a, v), _km(v, c)
                cut = max(BLUNT_MIN_KM, BLUNT_CUT * min(la, lc))
                if cut >= 0.8 * min(la, lc):
                    stuck.add(v)
                    continue
                p = (v[0] + (a[0] - v[0]) * cut / la, v[1] + (a[1] - v[1]) * cut / la)
                q = (v[0] + (c[0] - v[0]) * cut / lc, v[1] + (c[1] - v[1]) * cut / lc)
                cand = pts[:wi] + [p, q] + pts[wi + 1:]
                if acceptable(key, orig, cand):
                    pts = cand
                    blunted[1] += 1
                    continue
                stuck.add(v)
            blunted[2] += sum(1 for i in range(1, len(pts) - 1) if _turn(pts[i - 1], pts[i], pts[i + 1]) > blunt)
            chosen = pts
        current[key] = chosen
        boxes[key] = bbox(chosen)
        used.append(dict(kind=key_kind[key], at=[round(orig[0][1], 2), round(orig[0][0], 2)], km=round(sum(_km(a, b) for a, b in zip(orig, orig[1:]))),
                         points=[len(orig), len(chosen)], tolerance_km=round(tol, 2) if chosen is not orig else 0.0))

    out = []
    for t, polys in enumerate(terr):
        new_polys = []
        for pi, rings in enumerate(polys):
            new_rings = []
            for ri, r in enumerate(rings):
                ps = pieces[(t, pi, ri)]
                if ps is None or all(key is None or current[key] == list(key) for key, pts in ps):
                    new_rings.append(r)
                    continue
                ring = []
                for key, pts in ps:
                    if key is None:
                        seq = pts
                    else:
                        seq = current[key] if tuple(pts) == key else current[key][::-1]
                    ring.extend(seq[:-1])
                new_rings.append(ring)
            new_polys.append(Polygon(new_rings[0], new_rings[1:]))
        g = new_polys[0] if len(new_polys) == 1 else MultiPolygon(new_polys)
        if not g.is_valid:
            raise RuntimeError('angular: territory %d is not valid: %s' % (t, shapely.is_valid_reason(g)))
        out.append((g, result[t][1], result[t][2]))
    valid = bool(shapely.coverage_is_valid(np.array([o[0] for o in out], dtype=object)))
    if not valid:
        raise RuntimeError('angular: the theatre is no longer a valid coverage')
    report.append(dict(continent='Asia', step='angular', angular_km=tol_km, arcs=len(arcs), arcs_simplified=sum(1 for u in used if u['tolerance_km'] > 0),
                       arcs_at_full_tolerance=sum(1 for u in used if u['tolerance_km'] == tol_km),
                       border_points=[sum(u['points'][0] for u in used), sum(u['points'][1] for u in used)],
                       coverage_valid=valid, blunt_dropped_cut_left=blunted, arcs_detail=used))
    return out


def rings_of(g):
    out = []
    for p in getattr(g, 'geoms', [g]):
        if not isinstance(p, Polygon) or p.is_empty:
            continue
        for r in [p.exterior] + list(p.interiors):
            c = list(r.coords)[:-1]
            if len(c) >= 3:
                out.append(c)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src')
    ap.add_argument('out')
    ap.add_argument('--report')
    ap.add_argument('--asia-angular', default='full', choices=sorted(ASIA_ANGULAR_KM),
                    help='how far the inland borders of East Asia are straightened (default full: as North America)')
    a = ap.parse_args()

    ter, head = read_wdt(a.src)
    data = natural.load()
    land_all = data['land']
    report = []
    lines = [
        '# World Domination Tour territory geometry as lat/lon data, for code/shellmapsel.cpp.',
        '# North America and Europe: traced from the original click maps by modernization/tools/wdt/extract_wdt_map.py,',
        '# then cut to the coast and grown to it by modernization/tools/wdt/snap_wdt_map.py; Asia: the Red Alert 2 East Asia',
        '# theatre, built from Natural Earth provinces by snap_wdt_map.py. Do not edit by hand.',
        '# territory CONTINENT INDEX lat lon    reticle/centre of territory INDEX (0..29) on CONTINENT',
        '# ring CONTINENT INDEX lat lon ...     a boundary ring (even-odd if multiple rings) in lat/lon',
    ]
    for cont in ('NorthAmerica', 'Europe', 'Asia'):
        if cont == 'Asia':
            shapes = asia_shapes(data['atoms'])
            centres = []
            for g in shapes:
                rp = g.representative_point() if not g.is_empty else None
                centres.append((rp.y, rp.x) if rp is not None else (0.0, 0.0))
        else:
            shapes = [geo_to_shape(ter[(cont, i)]['rings']) for i in range(30)]
            centres = [(ter[(cont, i)]['lat'], ter[(cont, i)]['lon']) for i in range(30)]
        result = snap(cont, shapes, centres, land_all, CONTINENTS[cont], report)
        if cont == 'Asia':
            result = angular(result, theatre_land(result, land_all), ASIA_ANGULAR_KM[a.asia_angular], report,
                             blunt=BLUNT_TURN if a.asia_angular == 'blunt' else 0.0)
        if cont == 'Asia':
            lines.append('# Asia: territories in the order of the Red Alert 2 tour list')
        for i, (g, lat, lon) in enumerate(result):
            lines.append('territory %s %d %.3f %.3f' % (cont, i, lat, lon))
            for r in rings_of(g):
                lines.append('ring %s %d ' % (cont, i) + ' '.join('%.4f %.4f' % (y, x) for x, y in r))
        print(cont, 'done', flush=True)

    with open(a.out, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    if a.report:
        json.dump(report, open(a.report, 'w'), indent=1)
    for rep in report:
        if rep.get('step') == 'angular':
            print(rep['continent'], 'angular', rep['angular_km'], 'km: coverage valid', rep['coverage_valid'],
                  'arcs straightened', rep['arcs_simplified'], 'of', rep['arcs'], 'border points', rep['border_points'],
                  'blunt dropped/cut/left', rep.get('blunt_dropped_cut_left'))
        else:
            print(rep['continent'], 'coverage valid', rep['coverage_valid'], 'islands added', rep['islands_added'])


if __name__ == '__main__':
    main()
