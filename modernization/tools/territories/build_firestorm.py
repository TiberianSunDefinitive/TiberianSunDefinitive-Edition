#!/usr/bin/env python3
"""
Adds the Firestorm stages to Shell\\CAMPAIGNMAP.TXT. Firestorm's map-selection art is not in the
installed files, so there is no original overlay to trace: each stage's region on offer and the
ground already won are drawn from the provinces of the places the missions are set in
(code/shellmapsel.cpp, MAPSEL01.INI).

Stage FSGDI0n is the screen shown after mission n; it offers mission n+1 (click colour n+1,
as in MAPSEL01.INI) and shows the missions already won as the side's own ground.

Usage: py build_firestorm.py <CAMPAIGNMAP.TXT in> <CAMPAIGNMAP.TXT out> [--report JSON]
"""
import sys, os, json, unicodedata
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *
import build_campaign as bc
from shapely.geometry import MultiPolygon, Polygon
from shapely.ops import unary_union


def ascii_name(text):
    return unicodedata.normalize('NFKD', text).encode('ascii', 'ignore').decode().lower()


EGY = 'EGY'
POL = 'POL'
# Mission regions: (title, [(country, [province name prefixes] or None for the whole country)]).
GDI = [
    ('Alexandria, Egypt', [(EGY, ['al iskandariyah'])]),
    ('Central Nile Delta, Egypt', [(EGY, ['kafr ash', 'al gharbiyah', 'al minufiyah'])]),
    ('The Sinai mountains, Egypt', [(EGY, ['janub sina'])]),
    ('Pomerania around Gdansk, Poland', [(POL, ['pomeranian'])]),
    ('La Paz, Bolivia', [('BOL', ['la paz'])]),
    ('The Altiplano, Bolivia', [('BOL', ['oruro', 'potos'])]),
    ('Trondelag, Norway', [('NOR', ['nord-tr', 'sor-tr', 'sr-tr'])]),
    ('Jamtland, Sweden', [('SWE', ['jamtland', 'jmtland'])]),
    ('Kuyavia around Bydgoszcz, Poland', [(POL, ['kuyavian'])]),
]
NOD = [
    ('Cairo, Egypt', [(EGY, ['al qahirah', 'al qalyubiyah'])]),
    ('Asyut, Egypt', [(EGY, ['asyut'])]),
    ('The Nile Delta, Egypt', [(EGY, ['kafr ash', 'al gharbiyah', 'al minufiyah', 'ad daqahliyah', 'ash sharqiyah', 'dumyat'])]),
    ('The Mediterranean coast around El Alamein, Egypt', [(EGY, ['matruh'])]),
    ('Kufra, Libya', [('LBY', ['al kufrah'])]),
    ('Crete, Greece', [('GRC', ['kriti'])]),
    ('Turkey', [('TUR', None)]),
    ('The Afar region, Ethiopia', [('ETH', ['afar'])]),
    ('Kuyavia around Bydgoszcz, Poland', [(POL, ['kuyavian'])]),
]
MOVIES = {'FSGDI': 'FSGMAP', 'FSNOD': 'FSNMAP'}


def region_geometry(world, spec):
    parts = []
    for iso, names in spec:
        found = 0
        for a in world.atoms:
            if a['adm0'] != iso:
                continue
            n = ascii_name(a['name'])
            if names is None or any(n.startswith(p) for p in names):
                parts.append(a['geom'])
                found += 1
        if found == 0:
            raise SystemExit('no province for %s %s' % (iso, names))
    return unary_union(parts).buffer(0.01).buffer(-0.01)


def rings_of(geom, land, name, keep_all=False):
    g = bc.clean(geom.intersection(land), keep_all=keep_all)
    out = []
    if g is None:
        return out
    for part in g.geoms:
        part = part.simplify(0.004)
        if part.is_empty or part.geom_type != 'Polygon':
            continue
        for r in [part.exterior] + list(part.interiors):
            c = np.asarray(r.coords)[:-1]
            if len(c) >= 3:
                out.append((name, [(la, lo) for lo, la in c]))
    return out


def main():
    args = sys.argv[1:]
    report_path = None
    if '--report' in args:
        i = args.index('--report')
        report_path = args[i + 1]
        del args[i:i + 2]
    src, dst = args
    world = bc.World()
    land = None
    text = open(src).read()
    text = '\n'.join(l for l in text.split('\n')) .rstrip('\n') + '\n'
    from shapely.strtree import STRtree
    land = unary_union(world.land_parts)
    report = {}
    for prefix, regions, side in (('FSGDI', GDI, 'G'), ('FSNOD', NOD, 'N')):
        geoms = [region_geometry(world, spec) for _, spec in regions]
        for n in range(1, len(regions)):
            label = '%s%02d' % (prefix, n)
            lines = ['stage %s %s%02d' % (label, MOVIES[prefix], n + 1), 'fit 0 0']
            held = unary_union(geoms[:n])
            target = geoms[n].difference(held)
            # The mission just won may share a province with the next one; the next keeps its own ground.
            if target.is_empty:
                target = geoms[n]
            rings = rings_of(held.difference(target), land, side) + rings_of(target, land, 'T%d' % (n + 1), keep_all=True)
            for layer, ring in rings:
                lines.append('ring %s %s' % (layer, ' '.join('%.4f %.4f' % (la, lo) for la, lo in ring)))
            text += '\n'.join(lines) + '\n'
            report[label] = dict(held=[r[0] for r in regions[:n]], offered=regions[n][0])
            print(label, regions[n][0], flush=True)
    open(dst, 'w', newline='\n').write(text)
    if report_path:
        json.dump(report, open(report_path, 'w'), indent=1)


if __name__ == '__main__':
    main()
