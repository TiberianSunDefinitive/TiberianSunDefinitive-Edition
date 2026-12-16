#!/usr/bin/env python3
"""Builds Shell/WDTMAP_V2.TXT for the World Domination Tour at global scale (wave 3300).

Today's file (North America, Europe, East Asia: 90 territories) is copied whole and unchanged as the first part of
the new file; then the province-built theatres of theatres/world.json follow, each from its table
(theatres/<Token>.py, see theatres/README.md), in part order:

1. provinces to territories: each table's selectors resolved (theatre_lib), on 1:10m land, minus what the original
   theatres cover;
2. gaps: land that no original theatre covers, that is nobody's (not "outside" in world.json, not in the domain of a
   theatre without a table) and not claimed, within GAP_KM of a new territory, is given to the nearest new territory
   (split between several by nearest distance, on a local plane): slivers along the original theatres' stylised
   borders, slivers between new theatres, and what a table left unclaimed;
3. far and small pieces dropped (MIN_PIECE_KM2, the table's sea_km), holes under MIN_HOLE_KM2 filled;
4. all new territories simplified together as one coverage (shapely.coverage_simplify, SIMPLIFY_NEW degrees), with
   the original territories in the coverage so that the borders against them are shared lines, and each territory
   piece at the antimeridian mirrored across it so that the cut at +/-180 stays exactly on the meridian; afterwards
   the borders against the original theatres are put back exactly on the original lines (the original theatres'
   own rings never change);
5. inland borders straightened in East Asia's 'full' style (snap_wdt_map.angular()'s method over all new theatres at
   once): borders between two new territories, also of two theatres, are one arc simplified once, so both sides keep
   the same line; borders against the original theatres and along the antimeridian stay as they are. Each theatre's
   tolerance follows East Asia's rule: 47 km for East Asia's median territory size, scaled by the square root of the
   theatre's median territory size (the same median edge length relative to territory size); an arc between two
   theatres takes the smaller tolerance;
6. reticles: the table's, or a point inside the territory's largest piece; then moved, as little as possible, to lie
   at least RETICLE_KM inside the built territory (place_reticle; part I, 2026-12-14).

Usage:
    py -X utf8 -I build_world_map.py <out WDTMAP_V2.TXT> [--src <today's WDTMAP_V2.TXT>] [--tokens T1,T2]
        [--tables DIR] [--report report.json] [--check-asia] [--allow-partial]
  --src: default <GAME>/Shell/WDTMAP_V2.TXT (read only); it must hold only the three original theatres.
  --check-asia: also rebuild East Asia with snap_wdt_map.py's own code and compare it with the Asia lines of --src.
  --allow-partial: build tables that do not pass theatre_check.py (tests of the tools only).
"""
import argparse
import collections
import json
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import theatre_lib as tl           # noqa: E402
import snap_wdt_map as snapmod     # noqa: E402
import numpy as np                 # noqa: E402
import shapely                     # noqa: E402
from shapely import affinity       # noqa: E402
from shapely.geometry import LineString, MultiPoint, MultiPolygon, Point, Polygon, box   # noqa: E402
from shapely.ops import unary_union   # noqa: E402

GAP_KM = 60.0             # unowned land this close to a new territory joins the nearest one
SIMPLIFY_NEW = 0.03       # degrees: coverage simplification of the new theatres (East Asia: 0.02)
MIN_PIECE_KM2 = tl.MIN_PIECE_KM2   # smaller islands of a new territory are dropped (East Asia: 25)
MIN_HOLE_KM2 = 300.0      # smaller holes are filled (as snap_wdt_map.py)
ASIA_ANGULAR_KM = 47.0    # East Asia's 'full' tolerance ...
ASIA_MEDIAN_KM2 = None    # ... for East Asia's median territory size (measured from --src)
ANGULAR_MAX_KM = 150.0    # a theatre's tolerance is kept to this
TILE = 10.0               # degrees: the gap step works tile by tile
AM = 179.9999             # longitudes beyond this are put exactly on +/-180


def safe(op, a, b):
    """A GEOS overlay that retries on made-valid inputs, then at a 1e-9 degree grid, when GEOS fails."""
    try:
        return getattr(a, op)(b)
    except shapely.errors.GEOSException:
        pass
    a2, b2 = shapely.make_valid(a).buffer(0), shapely.make_valid(b).buffer(0)
    try:
        return getattr(a2, op)(b2)
    except shapely.errors.GEOSException:
        return getattr(shapely, op)(a2, b2, grid_size=1e-9)


def union(geoms):
    """unary_union that falls back to made-valid inputs and a 1e-9 degree grid when GEOS fails."""
    geoms = [g for g in geoms if g is not None and not g.is_empty]
    if not geoms:
        return Polygon()
    try:
        return unary_union(geoms)
    except shapely.errors.GEOSException:
        pass
    geoms = [shapely.make_valid(g).buffer(0) for g in geoms]
    try:
        return unary_union(geoms)
    except shapely.errors.GEOSException:
        return shapely.union_all(geoms, grid_size=1e-9)


RETICLE_KM = 15.0         # a reticle lies at least this far inside its territory (the originals' nearest: 10 to 12 km)


def place_reticle(g, lat, lon):
    """The reticle (lat, lon) if it lies RETICLE_KM inside g; else the nearest point that does (so the table's or the
    default choice moves as little as possible); else, for a territory too thin for that, the centre of the largest
    circle inside its largest piece. Works on a local plane around the reticle. (Part I, 2026-12-14: the build kept any
    reticle within 0.05 degrees of its territory, so a hand-set one could end up outside after straightening.)"""
    c = max(0.05, math.cos(math.radians(lat)))
    k = tl.R_KM * math.pi / 180.0

    def fwd(a):
        return np.column_stack(((a[:, 0] - lon) * c * k, (a[:, 1] - lat) * k))

    def back(x, y):
        return (lat + y / k, lon + x / (c * k))
    gl = shapely.transform(g, fwd)
    p = Point(0.0, 0.0)
    inner = gl.buffer(-RETICLE_KM)
    if not inner.is_empty:
        if inner.covers(p):
            return (lat, lon)
        q = shapely.ops.nearest_points(inner, p)[0]
        # step a hair further in so that rounding to 3 decimals stays inside the inner area
        q2 = shapely.ops.nearest_points(gl.buffer(-RETICLE_KM - 0.3), p)[0] if not gl.buffer(-RETICLE_KM - 0.3).is_empty else q
        nlat, nlon = back(q2.x, q2.y)
    else:
        big = max(tl.polys(gl), key=lambda s: s.area)
        m = shapely.maximum_inscribed_circle(big, 0.05)
        q = shapely.get_point(m, 0)
        nlat, nlon = back(q.x, q.y)
    return (round(nlat, 3), round(max(-180.0, min(180.0, nlon)), 3))


def log(*a):
    print('[%6.1f s]' % (time.time() - T0), *a, flush=True)


def snap_am(g):
    """Puts vertices within 1e-4 degrees of the antimeridian exactly on it."""
    def f(c):
        c = c.copy()
        c[c[:, 0] > AM, 0] = 180.0
        c[c[:, 0] < -AM, 0] = -180.0
        return c
    return shapely.transform(g, f)


# ------------------------------------------------------------------------------------------------ step 2: gaps

def split_nearest(piece, cands):
    """Splits a piece between candidate territories by nearest distance (Voronoi cells of points along their borders,
    on a local plane). cands: [(index, geometry)]. Returns {index: geometry}."""
    lat = piece.centroid.y
    c = max(0.2, math.cos(math.radians(lat)))
    region = piece.buffer(GAP_KM / tl.R_KM * 180.0 / math.pi / c)
    pts, owner = [], []
    for k, g in cands:
        b = shapely.segmentize(g.boundary.intersection(region), 0.02)
        for x, y in shapely.get_coordinates(b):
            pts.append((x * c, y))
            owner.append(k)
    if not pts:
        return {}
    arr = np.unique(np.array(pts), axis=0, return_index=True)
    idx = arr[1]
    mp = MultiPoint([pts[i] for i in idx])
    own = [owner[i] for i in idx]
    if len(own) == 1:
        return {own[0]: piece}
    local = affinity.scale(piece, xfact=c, yfact=1.0, origin=(0, 0))
    cells = shapely.voronoi_polygons(mp, extend_to=local.envelope.buffer(1.0), ordered=True)
    acc = collections.defaultdict(list)
    for cell, k in zip(cells.geoms, own):
        acc[k].append(cell)
    out = {}
    for k, cl in acc.items():
        g = tl.clean(safe('intersection', shapely.make_valid(union(cl)), local))
        if not g.is_empty:
            out[k] = affinity.scale(g, xfact=1.0 / c, yfact=1.0, origin=(0, 0))
    return out


def fill_gaps(terr, blockers, land, report):
    """terr: list of geometries (all new territories). blockers: geometry that gaps never take (original theatres,
    outside, theatres without a table). Returns the territories with the gaps given away."""
    tree = shapely.STRtree(terr)
    btree = shapely.STRtree(blockers)
    allb = unary_union([g.envelope for g in terr if not g.is_empty]).bounds
    add = collections.defaultdict(list)
    left = collections.Counter()
    given = 0.0
    lon0 = math.floor(allb[0] / TILE) * TILE
    lat0 = math.floor(allb[1] / TILE) * TILE
    x = lon0
    while x < allb[2] + 1.0:
        y = lat0
        while y < allb[3] + 1.0:
            tb = box(x, y, x + TILE, y + TILE)
            near = tree.query(tb.buffer(1.0))
            if len(near):
                lt = snap_am(shapely.clip_by_rect(land, x, y, x + TILE, y + TILE))
                if not lt.is_empty:
                    cut = [terr[i] for i in tree.query(tb)] + [blockers[i] for i in btree.query(tb)]
                    gap = tl.clean(safe('difference', lt, union(cut))) if cut else tl.clean(lt)
                    for p in tl.polys(gap):
                        km = tl.area_km2(p)
                        if km < 0.05:
                            continue
                        c = max(0.2, math.cos(math.radians(p.centroid.y)))
                        q = tree.query(p.buffer(GAP_KM / 111.0 / c))
                        cands = [(int(i), terr[i]) for i in q if tl.dist_km(p, terr[i]) <= GAP_KM]
                        if not cands:
                            left[round(p.centroid.y), round(p.centroid.x)] += km
                            continue
                        given += km
                        if len(cands) == 1:
                            add[cands[0][0]].append(p)
                        else:
                            for k, g in split_nearest(p, cands).items():
                                add[k].append(g)
            y += TILE
        x += TILE
    out = []
    for i, g in enumerate(terr):
        out.append(tl.clean(union([g] + add[i])) if add[i] else g)
    report['gaps_given_km2'] = round(given)
    report['gaps_left_km2'] = round(sum(left.values()))
    report['gaps_left_largest'] = [dict(lat=k[0], lon=k[1], km2=round(v)) for k, v in left.most_common(15)]
    return out


def fill_holes(g, others_tree, others):
    out = []
    for p in tl.polys(g):
        holes = []
        for h in p.interiors:
            hp = Polygon(h)
            if tl.area_km2(hp) >= MIN_HOLE_KM2:
                holes.append(h)
                continue
            occupied = any(tl.area_km2(others[i].intersection(hp)) > 1.0 for i in others_tree.query(hp) if others[i] is not g)
            if occupied:
                holes.append(h)
        out.append(Polygon(p.exterior, holes))
    return tl.clean(union(out)) if out else Polygon()


# ------------------------------------------------------------------------------------------------ step 4: coverage

def mirrors(g):
    """Mirror images, across the antimeridian, of the pieces of g that touch it."""
    out = []
    for p in tl.polys(g):
        x0, _, x1, _ = p.bounds
        if x1 >= 180.0:
            out.append(affinity.scale(p, xfact=-1.0, yfact=1.0, origin=(180.0, 0.0)))
        if x0 <= -180.0:
            out.append(affinity.scale(p, xfact=-1.0, yfact=1.0, origin=(-180.0, 0.0)))
    return out


def make_coverage(geoms):
    """The same geometries as a valid coverage: every boundary noded against every other (polygonize of the union of
    the boundaries), each face given to the first geometry that holds it; a face no geometry holds is left out."""
    arr = np.array(geoms, dtype=object)
    lines = shapely.union_all(shapely.boundary(arr))
    faces = shapely.get_parts(shapely.polygonize(shapely.get_parts(lines)))
    pts = shapely.point_on_surface(faces)
    tree = shapely.STRtree(arr)
    fi, gi = tree.query(pts, predicate='within')
    owner = {}
    for f, g in zip(fi, gi):
        if f not in owner or g < owner[f]:
            owner[f] = g
    groups = collections.defaultdict(list)
    for f, g in owner.items():
        groups[g].append(faces[f])
    return [tl.clean(union(groups[i])) if groups[i] else Polygon() for i in range(len(geoms))]


def simplify_coverage(terr, orig, report):
    """Simplifies the new territories as one coverage with the original territories and the antimeridian mirrors, then
    puts the borders against the original territories back on the original lines."""
    tree = shapely.STRtree(terr)
    near, orig_noded = [], []
    for o in orig:
        hits = tree.query(o, predicate='dwithin', distance=0.01)
        if len(hits):
            near.append(o)
            orig_noded.append(tl.clean(safe('difference', o, union([terr[i] for i in hits]))))
    cov = make_coverage(list(terr) + orig_noded)
    new_c, orig_c = cov[:len(terr)], cov[len(terr):]
    mir = []
    for g in new_c:
        mir.extend(mirrors(g))
    arr = np.array(new_c + orig_c + mir, dtype=object)
    report['coverage_valid_before'] = bool(shapely.coverage_is_valid(arr))
    simple = shapely.coverage_simplify(arr, SIMPLIFY_NEW)
    new_s = [tl.clean(shapely.make_valid(g)) for g in simple[:len(terr)]]
    orig_s = [tl.clean(shapely.make_valid(g)) for g in simple[len(terr):len(terr) + len(near)]]
    if not near:
        return new_s
    otree = shapely.STRtree(near)
    lens = []
    for g in orig_s:
        hits = otree.query(g)
        lens.extend(tl.polys(tl.clean(safe('difference', g, union([near[i] for i in hits])))) if len(hits) else tl.polys(g))
    for i, g in enumerate(new_s):
        hits = otree.query(g)
        if len(hits):
            new_s[i] = tl.clean(safe('difference', g, union([near[j] for j in hits])))
    tree = shapely.STRtree(new_s)
    add = collections.defaultdict(list)
    for p in lens:
        best, k = 0.0, None
        for i in tree.query(p, predicate='dwithin', distance=1e-7):
            ln = p.boundary.intersection(new_s[i].boundary).length
            if ln > best:
                best, k = ln, int(i)
        if k is not None:
            add[k].append(p)
    report['lenses_given'] = sum(len(v) for v in add.values())
    out = [tl.clean(union([g] + add[i])) if add[i] else g for i, g in enumerate(new_s)]
    # The overlays above can leave borders between two new territories noded a little differently on each side:
    # node them again (a sliver that lands in two territories goes to the first).
    out = make_coverage(out)
    report['coverage_valid_after'] = bool(shapely.coverage_is_valid(np.array(out, dtype=object)))
    return out


# ------------------------------------------------------------------------------------------------ step 5: angular

def angular_world(result, theatre_of, tols, land_geom, orig_union, report):
    """snap_wdt_map.angular() for all new territories at once. result: [(geometry, lat, lon)]; theatre_of[t]: the
    theatre of territory t; tols[theatre]: its tolerance in km. Segments with an original territory beyond them or
    along the antimeridian are fixed like coasts."""
    shapely.prepare(land_geom)
    shapely.prepare(orig_union)
    _seg, _km, _dp, _ring_runs = snapmod._seg, snapmod._km, snapmod._dp, snapmod._ring_runs
    terr = []
    for g, lat, lon in result:
        terr.append([[list(p.exterior.coords)[:-1]] + [list(h.coords)[:-1] for h in p.interiors] for p in snapmod._parts(g)])
    owner = {}
    for t, ps in enumerate(terr):
        for rings in ps:
            for r in rings:
                for i in range(len(r)):
                    owner.setdefault(_seg(r[i], r[(i + 1) % len(r)]), set()).add(t)
    labels = {}
    probe = snapmod.ANGULAR_PROBE
    for t, ps in enumerate(terr):
        g = result[t][0]
        shapely.prepare(g)
        for pi, rings in enumerate(ps):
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
                    if abs(a[0]) == 180.0 and a[0] == b[0]:
                        lab.append(('fixed',))
                        continue
                    mx, my = (a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0
                    dx, dy = b[0] - a[0], b[1] - a[1]
                    ln = math.hypot(dx, dy) or 1.0
                    nx, ny = -dy / ln * probe, dx / ln * probe
                    far = (mx - nx, my - ny) if shapely.contains_xy(g, mx + nx, my + ny) else (mx + nx, my + ny)
                    if shapely.contains_xy(orig_union, far[0], far[1]) or shapely.intersects(orig_union, LineString([a, b]).buffer(1e-6)):
                        lab.append(('fixed',))
                    elif shapely.contains_xy(land_geom, far[0], far[1]):
                        lab.append(('inland', t))
                    else:
                        lab.append(('coast',))
                for start, length in _ring_runs(lab):
                    if lab[start][0] != 'inland':
                        continue
                    if sum(_km(r[(start + k) % n], r[(start + k + 1) % n]) for k in range(length)) < snapmod.ANGULAR_MIN_INLAND_KM:
                        for k in range(length):
                            lab[(start + k) % n] = ('coast',)
                labels[(t, pi, ri)] = lab
    nodes = set()
    for (t, pi, ri), lab in labels.items():
        r = terr[t][pi][ri]
        for i in range(len(r)):
            if lab[i - 1] != lab[i]:
                nodes.add(r[i])
    for (t, pi, ri), lab in labels.items():
        r = terr[t][pi][ri]
        if lab[0][0] in ('shared', 'inland') and not any(p in nodes for p in r):
            a = min(r)
            nodes.add(a)
            nodes.add(max(r, key=lambda p: _km(a, p)))
    pieces, arcs, fixed, key_kind, key_tol = {}, {}, [], {}, {}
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
            if lab[i][0] in ('coast', 'fixed'):
                out.append((None, pts))
                fixed.append(pts)
            else:
                key = min(tuple(pts), tuple(pts[::-1]))
                arcs.setdefault(key, list(key))
                key_kind[key] = lab[i][0]
                if lab[i][0] == 'shared':
                    key_tol[key] = min(tols[theatre_of[lab[i][1]]], tols[theatre_of[lab[i][2]]])
                else:
                    key_tol[key] = tols[theatre_of[lab[i][1]]]
                out.append((key, pts))
        pieces[(t, pi, ri)] = out
    key_owner = collections.defaultdict(set)
    for (t, pi, ri), pcs in pieces.items():
        for key, pts in (pcs or []):
            if key is not None:
                key_owner[key].add(t)

    reticles = [(lon, lat) for g, lat, lon in result]
    current = dict(arcs)
    fixed_ls = [LineString(p) for p in fixed if len(p) >= 2]
    ftree = shapely.STRtree(fixed_ls)
    arc_keys = list(arcs)
    arc_index = {k: i for i, k in enumerate(arc_keys)}
    arc_ls = {k: LineString(v) for k, v in current.items()}
    atree = shapely.STRtree([LineString(k) for k in arc_keys])
    arc_box = {k: LineString(k).envelope for k in arc_keys}
    rtree = shapely.STRtree([Point(p) for p in reticles])

    def acceptable(key, orig, simple):
        ls = LineString(simple)
        if not ls.is_simple:
            return False
        ends = {simple[0], simple[-1]}
        area = shapely.box(*LineString(orig + simple).bounds)
        others = [fixed_ls[i] for i in ftree.query(area)]
        others += [arc_ls[arc_keys[i]] for i in atree.query(area) if arc_keys[i] != key]
        for o in others:
            inter = ls.intersection(o)
            if inter.is_empty:
                continue
            pts_ = [inter] if inter.geom_type == 'Point' else list(getattr(inter, 'geoms', []))
            if not all(q.geom_type == 'Point' and (q.x, q.y) in ends for q in pts_):
                return False
        flat = shapely.get_parts(shapely.get_parts(shapely.make_valid(Polygon(orig + simple[::-1]))))
        swept = unary_union([p for p in flat if isinstance(p, Polygon) and not p.is_empty] or [Polygon()])
        shapely.prepare(swept)
        probe_pts = [q for o in others for q in o.coords if q not in ends]
        probe_pts += [reticles[i] for i in rtree.query(area)]
        if probe_pts:
            arr = np.array(probe_pts)
            if shapely.contains_xy(swept, arr[:, 0], arr[:, 1]).any():
                return False
        if key_kind[key] == 'inland':
            try:
                wet = swept.difference(shapely.clip_by_rect(land_geom, *swept.bounds)) if not swept.is_empty else swept
                if not (wet.is_empty or snapmod.km2(wet) <= snapmod.ANGULAR_WATER_KM2):
                    return False
            except shapely.errors.GEOSException:
                return False
            if not swept.is_empty and swept.intersects(orig_union) and tl.area_km2(swept.intersection(orig_union)) > 0.5:
                return False
        near_r = [reticles[i] for i in rtree.query(area.buffer(1.0))]
        lo = LineString(orig)
        for q in near_r:
            d0 = lo.distance(Point(q)) * snapmod.KM
            d1 = ls.distance(Point(q)) * snapmod.KM
            if d1 < min(d0, snapmod.ANGULAR_RETICLE_KM) - 1e-9:
                return False
        return True

    used = []
    for key in sorted(arcs, key=lambda k: (-sum(_km(a, b) for a, b in zip(k, k[1:])), k)):
        orig = arcs[key]
        tol = key_tol[key]
        chosen = orig
        for attempt in range(8):
            simple = _dp(orig, tol)
            if len(simple) == len(orig):
                break
            if acceptable(key, orig, simple):
                chosen = simple
                break
            tol /= 2.0
        current[key] = chosen
        arc_ls[key] = LineString(chosen)
        used.append(dict(kind=key_kind[key], tol=key_tol[key], points=[len(orig), len(chosen)],
                         tolerance_km=round(tol, 2) if chosen is not orig else 0.0))

    def rebuild(t):
        new_polys = []
        for pi, rings in enumerate(terr[t]):
            new_rings = []
            for ri, r in enumerate(rings):
                pcs = pieces[(t, pi, ri)]
                if pcs is None or all(key is None or current[key] == list(key) for key, pts in pcs):
                    new_rings.append(r)
                    continue
                ring = []
                for key, pts in pcs:
                    seq = pts if key is None else (current[key] if tuple(pts) == key else current[key][::-1])
                    ring.extend(seq[:-1])
                if len(set(ring)) < 3:
                    return None
                new_rings.append(ring)
            try:
                new_polys.append(Polygon(new_rings[0], new_rings[1:]))
            except (ValueError, shapely.errors.GEOSException):
                return None
        g = new_polys[0] if len(new_polys) == 1 else MultiPolygon(new_polys)
        return g if g.is_valid else None

    # A territory the straightening broke (a ring collapsed, a ring crossed itself): its arcs go back to their
    # original shape, for both territories they divide, until every territory is valid.
    bad = []
    out_g = [None] * len(terr)
    todo = list(range(len(terr)))
    for _ in range(10):
        broken = []
        for t in todo:
            out_g[t] = rebuild(t)
            if out_g[t] is None:
                broken.append(t)
        if not broken:
            break
        again = set()
        for t in broken:
            bad.append(t)
            for pi in range(len(terr[t])):
                for ri in range(len(terr[t][pi])):
                    for key, pts in (pieces[(t, pi, ri)] or []):
                        if key is not None and current[key] != list(key):
                            current[key] = list(key)
                            again.update(x for x in key_owner.get(key, ()))
            again.add(t)
        todo = sorted(again)
    out = [(out_g[t] if out_g[t] is not None else result[t][0], result[t][1], result[t][2]) for t in range(len(terr))]
    valid = bool(shapely.coverage_is_valid(np.array([o[0] for o in out], dtype=object)))
    report['angular'] = dict(arcs=len(arcs), arcs_simplified=sum(1 for u in used if u['tolerance_km'] > 0),
                             arcs_at_full_tolerance=sum(1 for u in used if u['tolerance_km'] and u['tolerance_km'] == round(u['tol'], 2)),
                             border_points=[sum(u['points'][0] for u in used), sum(u['points'][1] for u in used)],
                             coverage_valid_in_memory=valid, territories_with_arcs_put_back=sorted(set(bad)))
    return out


# ------------------------------------------------------------------------------------------------ main

def check_asia(src):
    data = tl.natural_data()
    report = []
    shapes = snapmod.asia_shapes(data['atoms'])
    centres = []
    for g in shapes:
        rp = g.representative_point() if not g.is_empty else None
        centres.append((rp.y, rp.x) if rp is not None else (0.0, 0.0))
    result = snapmod.snap('Asia', shapes, centres, data['land'], snapmod.CONTINENTS['Asia'], report)
    result = snapmod.angular(result, snapmod.theatre_land(result, data['land']), snapmod.ASIA_ANGULAR_KM['full'], report)
    lines = ['# Asia: territories in the order of the Red Alert 2 tour list']
    for i, (g, lat, lon) in enumerate(result):
        lines.append('territory %s %d %.3f %.3f' % ('Asia', i, lat, lon))
        for r in snapmod.rings_of(g):
            lines.append('ring %s %d ' % ('Asia', i) + ' '.join('%.4f %.4f' % (y, x) for x, y in r))
    ref = [l.rstrip('\n') for l in open(src)]
    i0 = ref.index(lines[0])
    refa = [l for l in ref[i0:] if l.startswith('# Asia') or l.split(' ', 2)[1:2] == ['Asia']]
    return lines == refa, len(lines), len(refa)


def main():
    global T0, ASIA_MEDIAN_KM2
    T0 = time.time()
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--src', default=tl.ORIGINAL_MAP)
    ap.add_argument('--tokens')
    ap.add_argument('--tables')
    ap.add_argument('--report')
    ap.add_argument('--check-asia', action='store_true')
    ap.add_argument('--allow-partial', action='store_true')
    ap.add_argument('--checkpoint', help='pickle the territories after step 3 to this file (tests)')
    a = ap.parse_args()

    src_bytes = open(a.src, 'rb').read()
    toks = {ln.split()[1] for ln in src_bytes.decode('ascii').splitlines() if ln[:1] in 'tr' and len(ln.split()) > 2}
    if toks - set(tl.ORIGINAL_TOKENS):
        raise SystemExit('--src holds theatres other than the original three (%s): give the original file' % ', '.join(sorted(toks - set(tl.ORIGINAL_TOKENS))))
    if not src_bytes.endswith(b'\n'):
        raise SystemExit('--src does not end with a line end')
    report = dict(src=a.src, theatres={})
    if a.check_asia:
        same, n1, n2 = check_asia(a.src)
        report['asia_rebuilt_byte_for_byte'] = same
        log('East Asia rebuilt with snap_wdt_map.py: %d lines against %d in --src: %s' % (n1, n2, 'SAME' if same else 'DIFFERENT'))
        if not same:
            raise SystemExit('East Asia no longer rebuilds byte for byte')

    world = tl.load_world()
    entries = [e for e in world['theatres'] if e['source'] == 'provinces']
    if a.tokens:
        want = a.tokens.split(',')
        entries = [e for e in entries if e['token'] in want]
    else:
        entries = [e for e in entries if os.path.exists(tl.table_path(e['token'], a.tables))]
    if not entries:
        raise SystemExit('no tables to build')
    data = tl.natural_data()
    orig = tl.originals()
    orig_shapes = list(orig['shapes'].values())
    asia = [orig['shapes'][('Asia', i)] for i in range(30)]
    ASIA_MEDIAN_KM2 = float(np.median([tl.area_km2(g) for g in asia]))

    # Step 1: provinces to territories.
    terr, owner_t, tables, labels = [], [], {}, []
    for e in entries:
        tok = e['token']
        table = tl.load_table(tok, a.tables)
        tables[tok] = table
        dom = tl.domain(tok)
        errors = []
        shapes, claims, unclaimed = tl.territory_shapes(table, dom, errors)
        if errors and not a.allow_partial:
            raise SystemExit('%s: %d errors in the table (theatre_check.py %s): %s' % (tok, len(errors), tok, errors[0]))
        if len(shapes) != tl.TERRITORIES and not a.allow_partial:
            raise SystemExit('%s: %d territories' % (tok, len(shapes)))
        ret = tl.reticles_of(table, shapes)
        for i, g in enumerate(shapes):
            terr.append(snap_am(g))
            owner_t.append(tok)
            labels.append((tok, i, ret[i], table['territories'][i]))
        report['theatres'][tok] = dict(unclaimed_km2=round(sum(k for k, d, g in unclaimed)), territories=len(shapes))
        log(tok, len(shapes), 'territories resolved')

    # Step 2: gaps.
    present = {e['token'] for e in entries}
    own = tl.atom_owners(world, data['atoms'])
    blockers = list(orig_shapes)
    blockers += [a_['geom'] for a_, o in zip(data['atoms'], own) if o == 'outside' or (o and o not in present and o not in tl.ORIGINAL_TOKENS)]
    log('gaps ...')
    terr = fill_gaps(terr, blockers, data['land'], report)
    log('gaps: given %s km2, left %s km2' % (report['gaps_given_km2'], report['gaps_left_km2']))

    # Step 3: far and small pieces, holes, overlaps.
    dropped = collections.Counter()
    # A piece under MIN_PIECE_KM2 with land all round it is a sliver the gap step gave, not an islet: it goes to the
    # new territory it shares the longest border with (part I, 2026-12-14: 93 km2 of the Pamir between Xinjiang and
    # Central Asia were dropped as an islet and left ownerless). Islets and coastal fragments are still dropped; a
    # sliver that touches only original territories stays dropped (the original theatres never change). Keeping a
    # sliver with the territory the gap step chose made exclaves inside other territories, which broke the
    # straightening of their neighbours (western Russia lost its straight borders).
    land_parts = tl.polys(data['land'])
    ltree = shapely.STRtree(land_parts)

    def inland(p):
        """True if land surrounds the piece: under 15% sea in a 0.02 degree band around it. Coastal fragments that
        the gap step cuts off by a hairline stay dropped as before (keeping them added a thousand rings)."""
        ring = p.buffer(0.02).difference(p)
        near = [land_parts[j] for j in ltree.query(ring)]
        if not near:
            return False
        sea = tl.area_km2(safe('difference', ring, union(near)))
        return sea < 0.15 * tl.area_km2(ring)
    kept_slivers = 0.0
    before = list(terr)
    stree = shapely.STRtree(list(terr) + list(orig_shapes))   # cheap test first: a sliver touches another territory
    slivers = []
    for i, g in enumerate(terr):
        tb = tables[owner_t[i]]
        wrap = tl.wraps(tl.domain(owner_t[i]))
        kept, gone = tl.drop_far(g, tb['sea_km'], MIN_PIECE_KM2, wrap)
        if gone and not kept.is_empty:
            for p in tl.polys(tl.clean(safe('difference', g, kept))):
                km = tl.area_km2(p)
                if 0.05 <= km < MIN_PIECE_KM2 and any(j != i for j in stree.query(p, predicate='dwithin', distance=0.005)) \
                        and inland(p):
                    slivers.append(p)
        terr[i] = kept
    ktree = shapely.STRtree(terr)
    add = collections.defaultdict(list)
    for p in slivers:
        band = p.buffer(0.005)
        best, k = 0.0, None
        for j in ktree.query(band, predicate='intersects'):
            ln = safe('intersection', band, terr[j].boundary).length
            if ln > best:
                best, k = ln, int(j)
        if k is not None:
            add[k].append(p)
            kept_slivers += tl.area_km2(p)
    for k, ps in add.items():
        terr[k] = tl.clean(union([terr[k]] + ps))
    for i, g in enumerate(before):
        dropped[owner_t[i]] += max(0.0, tl.area_km2(g) - tl.area_km2(terr[i]))
    report['slivers_kept_km2'] = round(kept_slivers)
    report['slivers_kept'] = sorted('%s %d' % labels[k][:2] for k in add)
    ttree = shapely.STRtree(terr)
    terr = [fill_holes(g, ttree, terr) for g in terr]
    taken = None
    for i, g in enumerate(terr):
        if taken is not None and g.intersects(taken):
            terr[i] = tl.clean(safe('difference', g, taken))
        taken = terr[i] if taken is None else safe('union', taken, terr[i])
    for tok in present:
        report['theatres'][tok]['dropped_pieces_km2'] = round(dropped[tok])
    log('pieces and holes done (slivers kept: %s km2)' % report.get('slivers_kept_km2'))

    if a.checkpoint:
        import pickle
        pickle.dump(dict(terr=terr, owner_t=owner_t, labels=labels, report=report, present=sorted(present)), open(a.checkpoint, 'wb'))
        log('checkpoint written', a.checkpoint)
    return finish(a, entries, tables, terr, owner_t, labels, report, src_bytes, orig_shapes, present, data)


def finish(a, entries, tables, terr, owner_t, labels, report, src_bytes, orig_shapes, present, data):
    """Steps 4 to 6."""
    # Step 4: one coverage.
    terr = simplify_coverage(terr, orig_shapes, report)
    log('coverage simplified (input valid: %s)' % report['coverage_valid_before'])

    # Step 5: straightened inland borders.
    tols = {}
    for tok in present:
        med = float(np.median([tl.area_km2(g) for g, o in zip(terr, owner_t) if o == tok]))
        tols[tok] = min(ANGULAR_MAX_KM, ASIA_ANGULAR_KM * math.sqrt(med / ASIA_MEDIAN_KM2))
        report['theatres'][tok]['median_km2'] = round(med)
        report['theatres'][tok]['angular_km'] = round(tols[tok], 1)
    report['asia_median_km2'] = round(ASIA_MEDIAN_KM2)
    result = []
    for i, g in enumerate(terr):
        lat, lon = labels[i][2]
        result.append((g, lat, lon))
    land_geom = snap_am(data['land'])
    result = angular_world(result, owner_t, tols, land_geom, unary_union(orig_shapes), report)
    log('borders straightened: %s' % json.dumps({k: v for k, v in report['angular'].items()}))

    # Step 6: reticles, lines.
    lines = []
    rounded = []
    total_pts = 0
    for e in entries:
        tok = e['token']
        lines.append('# %s: %s, built from Natural Earth provinces by build_world_map.py' % (tok, e['name']))
        pts = rings = 0
        sizes = []
        moved = []
        for i, (g, lat, lon) in enumerate(result):
            if owner_t[i] != tok:
                continue
            idx = labels[i][1]
            # The file keeps 4 decimals (11 m): a territory that rounding would leave invalid (two edges closer
            # than that) is snap-rounded to the 1e-4 grid as a whole instead.
            r4 = shapely.transform(g, lambda c: np.round(c, 4))
            if not r4.is_valid:
                g = tl.clean(shapely.set_precision(g, 1e-4))
                rounded.append('%s %d' % (tok, idx))
            if not g.is_empty:
                nlat, nlon = place_reticle(g, lat, lon)
                if (nlat, nlon) != (lat, lon):
                    moved.append(idx)
                    lat, lon = nlat, nlon
            lines.append('territory %s %d %.3f %.3f' % (tok, idx, lat, lon))
            for r in snapmod.rings_of(g):
                for x, y in r:
                    if not -180.0 <= x <= 180.0:
                        raise SystemExit('%s %d: longitude %f out of range' % (tok, idx, x))
                lines.append('ring %s %d ' % (tok, idx) + ' '.join('%.4f %.4f' % (y, x) for x, y in r))
                pts += len(r)
                rings += 1
            sizes.append(tl.area_km2(g))
        total_pts += pts
        report['theatres'][tok].update(points=pts, rings=rings, smallest_km2=round(min(sizes)), largest_km2=round(max(sizes)),
                                       reticles_moved=moved)
        log('%-13s points %6d rings %4d territories %d smallest %.0f largest %.0f km2 angular %.1f km' % (
            tok, pts, rings, len(sizes), min(sizes), max(sizes), tols[tok]))
    report['snap_rounded'] = rounded
    if rounded:
        log('snap-rounded to the file grid (rounding alone left them invalid): %s' % ', '.join(rounded))
    text = src_bytes + ('\n'.join(lines) + '\n').encode('ascii')
    with open(a.out, 'wb') as f:
        f.write(text)
    orig_pts = sum(len(r) for k, d in tl.read_map(a.src).items() for r in d['rings'])
    # The file as written: the new territories one valid coverage, no overlap with any territory of the tour.
    geo = tl.read_map(a.out)
    keys = list(geo)
    shp = [tl.rings_to_shape(geo[k]['rings']) for k in keys]
    newi = [i for i, k in enumerate(keys) if k[0] not in tl.ORIGINAL_TOKENS]
    report['file_new_coverage_valid'] = bool(shapely.coverage_is_valid(np.array([shp[i] for i in newi], dtype=object)))
    tree = shapely.STRtree(shp)
    over = []
    for i in newi:
        for j in tree.query(shp[i]):
            if j != i and (j not in newi or j > i):
                km = tl.area_km2(safe('intersection', shp[i], shp[j]))
                if km > 1.0:
                    over.append(('%s %d' % keys[i], '%s %d' % keys[j], round(km, 1)))
    report['file_overlaps_over_1km2'] = sorted(over, key=lambda x: -x[2])
    report['file_reticles_outside'] = ['%s %d' % keys[i] for i in newi
                                       if not shp[i].covers(Point(geo[keys[i]]['lon'], geo[keys[i]]['lat']))]
    report['file_reticle_nearest_border_km'] = sorted(
        (round(tl.dist_km(Point(geo[keys[i]]['lon'], geo[keys[i]]['lat']), shp[i].boundary), 1), '%s %d' % keys[i])
        for i in newi)[:10]
    am = collections.Counter()
    for i in newi:
        for r in geo[keys[i]]['rings']:
            am['ring points at +/-180'] += int((np.abs(r[:, 1]) == 180.0).sum())
            if (np.abs(r[:, 1]) > 180.0).any():
                am['rings beyond +/-180'] += 1
    report['file_antimeridian'] = dict(am)
    log('file check: new coverage valid %s, overlaps over 1 km2 %d (largest %s), reticles outside %d, %s' % (
        report['file_new_coverage_valid'], len(over), over[0] if over else '-', len(report['file_reticles_outside']), dict(am)))
    report.update(bytes=len(text), points_new=total_pts, points_total=total_pts + orig_pts,
                  original_prefix_bytes=len(src_bytes), seconds=round(time.time() - T0))
    log('wrote %s: %d bytes, %d points (%d new); the first %d bytes are --src unchanged' % (
        a.out, len(text), total_pts + orig_pts, total_pts, len(src_bytes)))
    if a.report:
        json.dump(report, open(a.report, 'w'), indent=1)


T0 = time.time()
if __name__ == '__main__':
    main()
