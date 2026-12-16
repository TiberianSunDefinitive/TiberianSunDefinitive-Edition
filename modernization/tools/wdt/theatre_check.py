#!/usr/bin/env python3
"""Checks a new World Domination Tour theatre's table (theatres/<Token>.py) and draws it.

Usage: py -X utf8 -I theatre_check.py <Token> [--tables DIR] [--out PNG] [--no-picture] [--map WDTMAP_V2.TXT]

Resolves every selector against the theatre's provinces (theatre_atoms.py lists them) and reports as ERRORS:
not 30 territories; an unknown province (with the nearest names); a province claimed twice, or by another theatre's
table; more than 2,000 km2 of the theatre's land claimed by nobody (the provinces are listed); a territory in pieces
farther apart than the sea-link distance; a territory under 5,000 km2; more than 12 neighbours; a neighbour graph in
more than one piece; a capital on the wrong side of the axis split or next to the other side's ground at the start (next to
the front is a warning);
profile lists that are not 4 Strike Force, 4 Ion Blackout, 3 Mutated Hazard, 7 Low-Tech Recon (the two capitals
Capital Siege, the other ten Border Skirmish); a name longer than 20 characters, not plain ASCII, or used elsewhere in
the tour; an unknown biome, style, commander or challenge. WARNINGS: a territory under a quarter or over four times
the theatre's mean area; a side whose 15 start territories are not connected; a challenge that does not fit the
territory's rules.

Prints one line per territory (index, name, km2, neighbours, side at the start, profile, biome) and writes
<scratch>/check/<Token>.png: the territories in their start colours (GDI amber, Nod red, contested green; capitals
ringed), borders, index numbers and names, sea links in cyan, land nobody claims in magenta, the neighbouring theatres
in grey, on dark land and sea. Fast: provinces as they are, cut by the original theatres, without the build's
snapping and straightening (build_world_map.py); with --map, the territories of a built map file instead (sizes,
neighbours, sides and the picture then show the built outlines). Exit status 1 if there are errors.
"""
import argparse
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import theatre_lib as tl   # noqa: E402
import numpy as np         # noqa: E402
import shapely             # noqa: E402
from PIL import Image, ImageDraw, ImageFont   # noqa: E402
from shapely.ops import unary_union   # noqa: E402

COL_SEA = (10, 16, 26)
COL_LAND = (34, 36, 40)
COL_OTHER = (78, 80, 86)
COL_UNCLAIMED = (205, 60, 205)
COL_SIDE = {'GDI': (232, 168, 30), 'Nod': (196, 38, 34), 'Contested': (60, 170, 70)}
COL_BORDER = (16, 16, 18)
COL_LINK = (60, 200, 230)


def check(token, tables=None, picture=None, quiet=False, map_path=None):
    t0 = time.time()
    errors, warnings = [], []
    world = tl.load_world()
    entry = tl.theatre_entry(world, token)
    if entry['source'] != 'provinces':
        raise SystemExit('%s is an original theatre' % token)
    try:
        table = tl.load_table(token, tables)
    except (tl.TableError, SyntaxError, OSError) as e:
        print('ERROR', e)
        return 1
    if table['token'] != token:
        errors.append("the table's token is %r, its file is %s.py" % (table['token'], token))
    dom = tl.domain(token)
    cut = dom['cut']
    wrap = tl.wraps(dom)
    ters = table['territories']
    n = len(ters)
    if n != tl.TERRITORIES:
        errors.append('%d territories (30 wanted)' % n)

    shapes, claims, unclaimed = tl.territory_shapes(table, dom, errors)
    # Claims of other theatres' tables (only possible if world.json gives a province to two theatres).
    mine_atoms = {d['i'] for c in claims for d, _, _ in c}
    for tok, other in tl.other_tables(token, tables).items():
        try:
            odom = tl.domain(tok)
            oc = tl.resolve(other, odom, [])
        except Exception:
            continue
        both = mine_atoms & {d['i'] for c in oc for d, _, _ in c}
        for i in sorted(both):
            errors.append('province %d is claimed by this table and by %s' % (i, tok))
    free = sum(d['rest_km2'] for d in dom['atoms'])
    left = sum(km for km, d, g in unclaimed)
    if left > tl.UNCLAIMED_MAX_KM2:
        lst = ', '.join("%s %r %.0f" % (d['adm0'], d['name'], km) for km, d, g in unclaimed[:25])
        errors.append('%.0f km2 of the theatre\'s land is claimed by nobody (km2 per province): %s%s' % (
            left, lst, ' ...' if len(unclaimed) > 25 else ''))

    built = None
    if map_path:
        # The territories as a built map file draws them (build_world_map.py), instead of the provinces.
        geo = tl.read_map(map_path)
        built = [(token, t) in geo for t in range(n)]
        shapes = [tl.rings_to_shape(geo[(token, t)]['rings']) if (token, t) in geo else shapes[t] for t in range(n)]
    # Pieces, sizes.
    sizes = []
    for t, g in enumerate(shapes):
        kept, dropped = tl.drop_far(g, table['sea_km'], tl.MIN_PIECE_KM2, wrap)
        far = [x for x in dropped if x[1].startswith('farther')]
        if far:
            errors.append('territory %d %s is in pieces farther apart than %g km (%d pieces, %.0f km2 apart from its largest '
                          'piece; raise sea_km or split it)' % (t, ters[t]['name'], table['sea_km'], len(far), sum(x[0] for x in far)))
        sizes.append(tl.area_km2(g))
        if g.is_empty:
            errors.append('territory %d %s has no land' % (t, ters[t]['name']))
        elif sizes[-1] < tl.MIN_TERRITORY_KM2:
            errors.append('territory %d %s is %.0f km2 (at least 5,000)' % (t, ters[t]['name'], sizes[-1]))
    mean = sum(sizes) / max(1, len(sizes))
    for t, km in enumerate(sizes):
        if km and (km < mean / 4.0 or km > mean * 4.0):
            warnings.append('territory %d %s is %.0f km2, %.2f times the theatre\'s mean of %.0f' % (t, ters[t]['name'], km, km / mean, mean))

    # Neighbours, sides.
    adj, dist = tl.neighbours(shapes, table, wrap)
    for t in range(n):
        if len(adj[t]) > tl.MAX_NEIGHBOURS:
            errors.append('territory %d %s has %d neighbours (at most 12)' % (t, ters[t]['name'], len(adj[t])))
    for t in table['islands']:
        if not 0 <= t < n:
            errors.append('islands: no territory %d' % t)
    for a, b in table['links']:
        if not (0 <= a < n and 0 <= b < n):
            errors.append('links: no territory %d or %d' % (a, b))
    comps = tl.components(adj, range(n))
    if len(comps) > 1:
        errors.append('the neighbour graph is in %d pieces: %s (add islands or links)' % (
            len(comps), ' | '.join(','.join(str(x) for x in c) for c in comps)))
    reticles = tl.reticles_of(table, shapes)
    if built:
        reticles = [(geo[(token, t)]['lat'], geo[(token, t)]['lon']) if built[t] else reticles[t] for t in range(n)]
    for t, (lat, lon) in enumerate(reticles):
        if not shapes[t].is_empty and not shapes[t].buffer(0.05).contains(shapely.Point(lon, lat)):
            errors.append('territory %d %s: its reticle %.2f, %.2f is not inside it' % (t, ters[t]['name'], lat, lon))
    side, front, proj = tl.sides(table, reticles, adj, cut)
    start = {t: ('Contested' if t in front else side[t]) for t in range(n)}
    caps = table['capitals']
    for k, want in ((0, 'GDI'), (1, 'Nod')):
        c = caps[k]
        if not 0 <= c < n:
            errors.append('capitals: no territory %d' % c)
            continue
        if side[c] != want:
            errors.append('the %s capital %d %s lies on %s ground by the axis' % (want, c, ters[c]['name'], side[c]))
        bad = [u for u in adj[c] if start[u] not in (want, 'Contested')]
        if bad:
            errors.append('the %s capital %d %s is next to the other side\'s ground at the start: %s' % (
                want, c, ters[c]['name'], ', '.join('%d %s (%s)' % (u, ters[u]['name'], start[u]) for u in bad)))
        near = [u for u in adj[c] if start[u] == 'Contested']
        if near:
            warnings.append('the %s capital %d %s is next to the front at the start: %s (North America\'s New England '
                            'is too; acceptable, but deeper is better)' % (
                                want, c, ters[c]['name'], ', '.join('%d %s' % (u, ters[u]['name']) for u in near)))
    if caps[0] == caps[1]:
        errors.append('both capitals are territory %d' % caps[0])
    for s in ('GDI', 'Nod'):
        members = [t for t in range(n) if side[t] == s]
        cs = tl.components(adj, members)
        if len(cs) > 1:
            warnings.append('%s ground is in %d pieces: %s' % (s, len(cs), ' | '.join(','.join(str(x) for x in c) for c in cs)))

    # Profiles.
    seen = {}
    for pn, members in table['profiles'].items():
        if pn not in tl.PROFILE_MIX:
            errors.append('profiles: unknown profile %s (the lists are %s)' % (pn, ', '.join(tl.PROFILE_MIX)))
            continue
        if len(members) != tl.PROFILE_MIX[pn] or len(set(members)) != len(members):
            errors.append('profiles: %s lists %d territories (%d wanted)' % (pn, len(set(members)), tl.PROFILE_MIX[pn]))
        for m in members:
            if not 0 <= m < n:
                errors.append('profiles: %s names territory %d, which does not exist' % (pn, m))
            elif m in caps:
                errors.append('profiles: %s names capital %d (capitals are Capital Siege)' % (pn, m))
            elif m in seen:
                errors.append('profiles: territory %d is in %s and %s' % (m, seen[m], pn))
            seen[m] = pn
    for pn in tl.PROFILE_MIX:
        if pn not in table['profiles']:
            errors.append('profiles: %s is missing' % pn)

    # Names, biomes, optional keys.
    elsewhere = tl.tour_names(token, tables)
    names_here = {}
    try:
        import gen_wdtrules as gen
        pool = gen.POOL
    except Exception:
        gen, pool = None, None
    for t, ter in enumerate(ters):
        nm = ter['name']
        if not isinstance(nm, str) or not nm:
            errors.append('territory %d has no name' % t)
            continue
        if len(nm) > tl.NAME_MAX:
            errors.append('territory %d %r is %d characters long (at most 20)' % (t, nm, len(nm)))
        if not all(32 <= ord(ch) < 127 for ch in nm) or any(ch in nm for ch in '[];=,'):
            errors.append('territory %d %r: plain ASCII only, and none of [ ] ; = ,' % (t, nm))
        if nm in elsewhere:
            errors.append('territory %d %r is already the name of %s' % (t, nm, elsewhere[nm]))
        if nm in names_here:
            errors.append('territory %d %r: the same name as territory %d' % (t, nm, names_here[nm]))
        names_here[nm] = t
        if ter['biome'] not in tl.BIOMES:
            errors.append('territory %d %s: biome %r (one of %s)' % (t, nm, ter['biome'], ', '.join(tl.BIOMES)))
        for k, v in ter['keys'].items():
            if k == 'coast':
                if not isinstance(v, bool):
                    errors.append('territory %d %s: coast is True or False' % (t, nm))
            elif k == 'reticle':
                pass
            elif k == 'Style':
                if v not in tl.STYLES:
                    errors.append('territory %d %s: Style %r (one of %s)' % (t, nm, v, ', '.join(tl.STYLES)))
            elif k == 'CommanderGDI':
                if v not in tl.GDI_COMMANDERS:
                    errors.append('territory %d %s: CommanderGDI %r (one of %s)' % (t, nm, v, ', '.join(tl.GDI_COMMANDERS)))
            elif k == 'CommanderNod':
                if v not in tl.NOD_COMMANDERS:
                    errors.append('territory %d %s: CommanderNod %r (one of %s)' % (t, nm, v, ', '.join(tl.NOD_COMMANDERS)))
            elif k == 'Challenge':
                if pool is not None:
                    msg, fits = gen.check_challenge(v, tl.profile_of(table, t))
                    if msg:
                        errors.append('territory %d %s: Challenge %r: %s' % (t, nm, v, msg))
                    elif not fits:
                        warnings.append('territory %d %s: Challenge %r cannot be met under %s' % (t, nm, v, tl.profile_of(table, t)))
            else:
                errors.append('territory %d %s: unknown key %r (coast, reticle, Style, CommanderGDI, CommanderNod, Challenge)' % (t, nm, k))

    # Report.
    print('%s: %d territories, theatre land %.0f km2 (free of the original theatres), mean territory %.0f km2' % (
        token, n, free, mean))
    print(' idx  name                     km2   nb  neighbours            start      profile                   biome')
    for t in range(n):
        prof = tl.profile_of(table, t)
        print(' %3d  %-20s %9s  %3d  %-20s  %-9s  %-24s  %s%s' % (
            t, ters[t]['name'][:20], format(round(sizes[t]), ','), len(adj[t]), ','.join(str(u) for u in adj[t])[:20],
            start[t], prof, 'Mutated' if prof == 'RULE_MUTATED_HAZARD' else ters[t]['biome'],
            '  capital' if t in caps else ''))
    print('start: GDI %d, Nod %d, contested %d (%s); unclaimed %.0f km2' % (
        sum(1 for t in range(n) if start[t] == 'GDI'), sum(1 for t in range(n) if start[t] == 'Nod'), len(front),
        ', '.join('%d %s' % (t, ters[t]['name']) for t in front), left))
    for w in warnings:
        print('WARNING', w)
    for e in errors:
        print('ERROR', e)
    if picture is not False:
        path = picture or os.path.join(tl.SCRATCH, 'check', token + '.png')
        draw(path, token, table, shapes, reticles, start, adj, dist, unclaimed, cut, errors)
        print('picture', path)
    print('%d errors, %d warnings (%.1f s)' % (len(errors), len(warnings), time.time() - t0))
    return 1 if errors else 0


# ------------------------------------------------------------------------------------------------ picture

def _unwrapped_polys(g, cut):
    out = []
    for p in tl.polys(g):
        c = p.centroid.x
        dx = tl.unwrap(c, cut) - c
        out.append(tl.shift(p, dx) if abs(dx) > 1e-9 else p)
    return out


def _view_pieces(geom, lo, hi, la0, la1):
    """Parts of a plain-longitude geometry inside an unwrapped view [lo, hi], shifted into it."""
    out = []
    for k in (-360.0, 0.0, 360.0):
        a, b = max(-180.0, lo - k), min(180.0, hi - k)
        if a >= b:
            continue
        g = shapely.clip_by_rect(geom, a, la0, b, la1)
        if not g.is_empty:
            out.append(tl.shift(g, k) if k else g)
    return out


def draw(path, token, table, shapes, reticles, start, adj, dist, unclaimed, cut, errors, width=2400):
    allp = [p for g in shapes for p in _unwrapped_polys(g, cut)]
    if not allp:
        return
    x0, y0, x1, y1 = unary_union([p.envelope for p in allp]).bounds
    padx, pady = (x1 - x0) * 0.04 + 1.0, (y1 - y0) * 0.06 + 1.0
    x0, x1, y0, y1 = x0 - padx, x1 + padx, max(-89.0, y0 - pady), min(89.0, y1 + pady)
    mid = math.cos(math.radians(max(-70.0, min(70.0, (y0 + y1) / 2.0))))
    sx = width / (x1 - x0)
    sy = sx / mid
    height = max(400, int((y1 - y0) * sy))
    tol = 0.6 / sx

    def xy(c):
        return [((x - x0) * sx, (y1 - y) * sy) for x, y in c]

    img = Image.new('RGB', (width, height), COL_SEA)
    d = ImageDraw.Draw(img)

    def fill(geom, col, outline=None):
        for g in geom if isinstance(geom, list) else [geom]:
            for p in tl.polys(g.simplify(tol)):
                d.polygon(xy(p.exterior.coords), fill=col, outline=outline)
                for h in p.interiors:
                    d.polygon(xy(h.coords), fill=COL_LAND)

    data = tl.natural_data()
    fill(_view_pieces(data['land'], x0, x1, y0, y1), COL_LAND)
    world = tl.load_world()
    owner = tl.atom_owners(world, data['atoms'])
    vb = []
    for k in (-360.0, 0.0, 360.0):
        a, b = max(-180.0, x0 - k), min(180.0, x1 - k)
        if a < b:
            vb.append(shapely.box(a, y0, b, y1))
    vbox = unary_union(vb)
    others = [a['geom'] for a, o in zip(data['atoms'], owner) if o not in ('', 'outside', token) and a['geom'].intersects(vbox)]
    orig = tl.originals()
    others += [g for g in orig['shapes'].values() if g.intersects(vbox)]
    for g in others:
        fill(_view_pieces(g, x0, x1, y0, y1), COL_OTHER)
    fill([p for km, dd, g in unclaimed for p in _unwrapped_polys(g, cut)], COL_UNCLAIMED)
    for t, g in enumerate(shapes):
        mask = Image.new('L', img.size, 0)
        md = ImageDraw.Draw(mask)
        for p in _unwrapped_polys(g.simplify(tol), cut):
            md.polygon(xy(p.exterior.coords), fill=255)
            for h in p.interiors:
                md.polygon(xy(h.coords), fill=0)
        img.paste(COL_SIDE[start[t]], (0, 0), mask)
    for t, g in enumerate(shapes):
        for p in _unwrapped_polys(g.simplify(tol), cut):
            for r in [p.exterior] + list(p.interiors):
                d.line(xy(r.coords), fill=COL_BORDER, width=2)

    def rpos(t):
        lat, lon = reticles[t]
        return ((tl.unwrap(lon, cut) - x0) * sx, (y1 - lat) * sy)

    for t in range(len(shapes)):
        for u in adj[t]:
            if u > t and dist.get((t, u), 0.0) > tl.TOUCH_KM:
                d.line([rpos(t), rpos(u)], fill=COL_LINK, width=2)
    try:
        font = ImageFont.truetype('arial.ttf', 17)
        big = ImageFont.truetype('arialbd.ttf', 22)
    except OSError:
        font = big = ImageFont.load_default()
    for t in range(len(shapes)):
        x, y = rpos(t)
        if t in table['capitals']:
            d.ellipse([x - 11, y - 11, x + 11, y + 11], outline=(255, 255, 255), width=3)
        d.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(255, 255, 255))
        d.text((x + 6, y - 20), '%d %s' % (t, table['territories'][t]['name']), font=font, fill=(255, 255, 255),
               stroke_width=3, stroke_fill=(0, 0, 0))
    d.text((12, 10), '%s  (%d errors)  GDI amber, Nod red, contested green, capitals ringed, sea links cyan, unclaimed magenta' % (
        token, len(errors)), font=big, fill=(230, 230, 230), stroke_width=3, stroke_fill=(0, 0, 0))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('token')
    ap.add_argument('--tables', help='folder of the tables (default theatres/)')
    ap.add_argument('--out', help='picture path (default <scratch>/check/<Token>.png)')
    ap.add_argument('--no-picture', action='store_true')
    ap.add_argument('--map', help='draw and measure the territories of a built WDTMAP_V2.TXT (build_world_map.py) instead of the provinces')
    a = ap.parse_args()
    sys.exit(check(a.token, a.tables, False if a.no_picture else a.out, map_path=a.map))


if __name__ == '__main__':
    main()
