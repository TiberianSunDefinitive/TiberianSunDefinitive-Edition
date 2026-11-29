#!/usr/bin/env python3
"""
Checks a CAMPAIGNMAP.TXT for the faults the v2 mission-selection screen showed: interior holes,
slivers, overlaps between the layers of a stage, a target without a region, and long straight
edges that run across land away from the coast and from a real border.

Usage: py verify_campaign.py <CAMPAIGNMAP.TXT> [--straight DEGREES]
"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *
import natural
from shapely.geometry import Polygon, MultiPolygon, LineString
from shapely.ops import unary_union
from shapely.strtree import STRtree

KM = 111.32


def km2(g):
    c = g.centroid
    return g.area * KM * KM * math.cos(math.radians(c.y))


def stage_geoms(st):
    """Per layer: polygons from rings, holes assigned to the ring that contains them (even-odd)."""
    layers = {}
    for k, v in st['rings']:
        layers.setdefault(k, []).append(Polygon([(lo, la) for la, lo in v]).buffer(0))
    out = {}
    for k, polys in layers.items():
        acc = None
        for p in sorted(polys, key=lambda g: -g.area):
            acc = p if acc is None else acc.symmetric_difference(p)
        out[k] = acc
    return out


def main():
    path = sys.argv[1]
    straight = 1.0
    if '--straight' in sys.argv:
        straight = float(sys.argv[sys.argv.index('--straight') + 1])
    st = read_campaign(path)
    data = natural.load()
    land = data['land']
    coast = land.boundary
    borders = [a['geom'].boundary for a in data['atoms']]
    btree = STRtree(borders)
    problems = 0
    only = [a for a in sys.argv[2:] if not a.startswith('--') and not a.replace('.', '').isdigit()]
    for label in sorted(st):
        if only and label not in only:
            continue
        geoms = stage_geoms(st[label]) if st[label]['rings'] else {}
        keys = {t[0] for t in st[label]['targets']}
        keys |= {int(k[1:]) for k in geoms if k[0] == 'T'}
        msgs = []
        for k in sorted(geoms):
            g = geoms[k]
            parts = list(g.geoms) if hasattr(g, 'geoms') else [g]
            for p in parts:
                if p.geom_type != 'Polygon':
                    continue
                if km2(p) < (500 if k[0] == 'T' else 1000):
                    msgs.append('%s: part of %.0f km2' % (k, km2(p)))
                for h in p.interiors:
                    hp = Polygon(h)
                    if km2(hp) < 100000:
                        msgs.append('%s: hole of %.0f km2' % (k, km2(hp)))
                    elif hp.area * 2 / hp.length < 0.3:
                        msgs.append('%s: thin hole' % k)
                ring = np.asarray(p.exterior.coords)
                for a, b in zip(ring[:-1], ring[1:]):
                    length = math.hypot(b[0] - a[0], b[1] - a[1])
                    if length >= straight:
                        seg = LineString([a, b])
                        near_edge = seg.distance(coast) < 0.05
                        if not near_edge:
                            cand = btree.query(seg.buffer(0.4))
                            near_edge = any(borders[i].distance(seg) < 0.4 for i in cand) and any(
                                borders[i].buffer(0.4).contains(seg) for i in cand)
                        if not near_edge:
                            msgs.append('%s: straight edge of %.1f deg at %.1f,%.1f' % (k, length, (a[1] + b[1]) / 2, (a[0] + b[0]) / 2))
        names = sorted(geoms)
        for i, a in enumerate(names):
            for b in names[i + 1:]:
                inter = geoms[a].intersection(geoms[b])
                if km2(inter) > 500 if not inter.is_empty else False:
                    msgs.append('%s overlaps %s by %.0f km2' % (a, b, km2(inter)))
        for key in keys:
            if 'T%d' % key not in geoms:
                msgs.append('target %d has no region' % key)
        status = 'ok' if not msgs else '%d problems' % len(msgs)
        print(label, status)
        for m in msgs[:12]:
            print('   ', m)
        problems += len(msgs)
    print('total problems', problems)


if __name__ == '__main__':
    main()
