"""Builds WDTRULES.INI: the rule profiles, set-map seeds, start sides and adjacency
graph for the World Domination Tour's 60 original territories.

Sources: the territory names and map positions from the original WDTMAP.INI, and the
adjacency measured from the original click maps (see wdt_adjacency.py). East Asia, the
Red Alert 2 tour's third theatre, has no click map in the game files: its names come from
snap_wdt_map.py (the C&C wiki's list) and its positions and adjacency from its outlines
in WDTMAP_V2.TXT. Everything else here (which profile a territory gets, its biome, its
seed) is new design data; the Westwood Online server that held the real per-territory
settings is gone.

Usage: python gen_wdtrules.py <work_wdt dir> <WDTMAP_V2.TXT> <out WDTRULES.INI> [more out paths]
"""
import sys, os, re, collections
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wdt_adjacency import load, neighbours

GAP = 12.0          # click-map pixels; bridges the sea gaps (Channel, Baltic, Sicily strait)
FRONT_SIZE = 4      # contested territories a cycle opens with

def read_ini(path):
    d = collections.OrderedDict(); sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line: continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip(); d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1); d[sec][k.strip()] = v.strip()
    return d

PROFILES = collections.OrderedDict([
    ('RULE_BORDER_SKIRMISH', dict(Name='Border Skirmish', Summary='Mid-tech armor fight. No superweapons.',
        TechLevel=6, Credits=7500, UnitCount=6, Bases='yes', MCVRedeploy='yes', Crates='no', ShortGame='yes',
        FogOfWar='no', TiberiumCreatures='no', BlueTiberium='no', Veinholes=0, IonStorms='None',
        Superweapons='no', AllowMCV='yes', LoadoutBudget=12000)),
    ('RULE_LOWTECH_RECON', dict(Name='Low-Tech Recon', Summary='Tier 4 cap. Crates on. Fast frontier skirmish.',
        TechLevel=4, Credits=5000, UnitCount=8, Bases='yes', MCVRedeploy='yes', Crates='yes', ShortGame='yes',
        FogOfWar='no', TiberiumCreatures='no', BlueTiberium='no', Veinholes=0, IonStorms='None',
        Superweapons='no', AllowMCV='yes', LoadoutBudget=10000)),
    ('RULE_STRIKE_FORCE_NO_MCV', dict(Name='Strike Force', Summary='No construction yard. Win with the force you bring.',
        TechLevel=8, Credits=0, UnitCount=10, Bases='no', MCVRedeploy='no', Crates='yes', ShortGame='no',
        FogOfWar='no', TiberiumCreatures='no', BlueTiberium='no', Veinholes=0, IonStorms='Low',
        Superweapons='no', AllowMCV='no', LoadoutBudget=18000)),
    ('RULE_ION_BLACKOUT', dict(Name='Ion Blackout', Summary='Night fight under ion storms. Fog regrows. No superweapons.',
        TechLevel=10, Credits=10000, UnitCount=6, Bases='yes', MCVRedeploy='yes', Crates='no', ShortGame='yes',
        FogOfWar='yes', TiberiumCreatures='no', BlueTiberium='yes', Veinholes=0, IonStorms='Frequent',
        Superweapons='no', AllowMCV='yes', LoadoutBudget=14000)),
    ('RULE_MUTATED_HAZARD', dict(Name='Mutated Hazard', Summary='Mutated ground, Tiberium life, veinholes, rich blue fields.',
        TechLevel=7, Credits=7500, UnitCount=6, Bases='yes', MCVRedeploy='yes', Crates='no', ShortGame='yes',
        FogOfWar='no', TiberiumCreatures='yes', BlueTiberium='yes', Veinholes=3, IonStorms='None',
        Superweapons='no', AllowMCV='yes', LoadoutBudget=12000, Biome='Mutated', Tiberium=75, TiberiumFields=60)),
    ('RULE_CAPITAL_SIEGE', dict(Name='Capital Siege', Summary='Two against two. Full arsenal, superweapons on, fight to the last unit.',
        TechLevel=10, Credits=12500, UnitCount=10, Bases='yes', MCVRedeploy='yes', Crates='no', ShortGame='no',
        FogOfWar='no', TiberiumCreatures='no', BlueTiberium='yes', Veinholes=0, IonStorms='None',
        Superweapons='yes', AllowMCV='yes', LoadoutBudget=16000, Players=4, Width=2, Height=2)),
])

# Continent design tables. Axis: (ax, ay) so that a*x + b*y grows from GDI ground to Nod ground.
CONTINENTS = collections.OrderedDict([
    ('NorthAmerica', dict(id=0, click='WDT.MIX__AMERCLICK1.PCX', axis=(0.0, 1.0),
        capital=(7, 28),
        profile={'RULE_STRIKE_FORCE_NO_MCV': (3, 8, 10, 14), 'RULE_ION_BLACKOUT': (11, 18, 23, 24),
                 'RULE_MUTATED_HAZARD': (9, 17, 19), 'RULE_LOWTECH_RECON': (0, 2, 5, 22, 26, 27, 29)},
        biome={'Desert': (15, 16, 17, 22, 23, 27), 'Tundra': (1, 2, 4, 5), 'Taiga': (0, 3, 8, 10, 14, 28)},
        coast=(0, 4, 6, 7, 13, 15, 24, 25, 26, 27, 29))),
    ('Europe', dict(id=1, click='WDT.MIX__EUROCLICK1.PCX', axis=(0.5, 1.0),
        capital=(1, 25),
        profile={'RULE_STRIKE_FORCE_NO_MCV': (15, 20, 21, 26), 'RULE_ION_BLACKOUT': (19, 23, 24, 29),
                 'RULE_MUTATED_HAZARD': (10, 11, 18), 'RULE_LOWTECH_RECON': (0, 2, 4, 5, 12, 27, 28)},
        biome={'Desert': (25, 26, 27, 28, 29), 'Tundra': (2, 3, 4, 9), 'Taiga': (8, 10, 15, 20)},
        coast=(0, 1, 5, 9, 12, 14, 16, 17, 19, 21, 22, 23, 24, 27))),
    # East is GDI ground (Japan, Korea, the coast), the interior and the plateau Nod's.
    ('Asia', dict(id=3, geo=True, axis=(-1.0, 0.0),
        capital=(7, 10),
        profile={'RULE_STRIKE_FORCE_NO_MCV': (6, 12, 25, 28), 'RULE_ION_BLACKOUT': (13, 17, 21, 26),
                 'RULE_MUTATED_HAZARD': (1, 11, 23), 'RULE_LOWTECH_RECON': (0, 2, 3, 9, 15, 27, 29)},
        biome={'Desert': (0, 1, 2), 'Tundra': (9, 10, 11), 'Taiga': (3, 4)},
        coast=(5, 6, 7, 8, 16, 18, 19, 23, 24, 25, 26, 27, 28))),
])

GEO_TOUCH_KM = 30.0     # outlines this close are neighbours
GEO_SEA_KM = 400.0      # an island theatre's nearest outlines across the sea, up to this far
ISLANDS = (6, 7, 8, 25, 27, 28)   # East Asia territories reached by sea (Korea counts: its land link is Liaoning only)


def geo_neighbours(geo_path):
    """Adjacency and reticle positions of the East Asia territories, from their outlines."""
    import math
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'territories'))
    import tcommon  # noqa: F401  (TERRITORY_PYLIB)
    from shapely.geometry import Polygon
    shapes = {}
    centre = {}
    for ln in open(geo_path):
        w = ln.split()
        if not w or w[0].startswith('#') or w[1] != 'Asia':
            continue
        t = int(w[2])
        if w[0] == 'territory':
            centre[t] = (float(w[3]), float(w[4]))
        else:
            v = [float(x) for x in w[3:]]
            p = Polygon([(v[i + 1], v[i]) for i in range(0, len(v), 2)]).buffer(0)
            shapes[t] = p if t not in shapes else shapes[t].symmetric_difference(p)
    km = 111.32 * math.cos(math.radians(35.0))
    dist = {(a, b): shapes[a].distance(shapes[b]) * km for a in range(30) for b in range(30) if a != b}
    adj = {t: [u for u in range(30) if u != t and dist[(t, u)] <= GEO_TOUCH_KM] for t in range(30)}
    for t in ISLANDS:
        near = sorted((dist[(t, u)], u) for u in range(30) if u != t)
        for d, u in near[:3]:
            if d <= GEO_SEA_KM and u not in adj[t]:
                adj[t].append(u)
                adj[u].append(t)
    for t in adj:
        adj[t] = sorted(set(adj[t]))
    return adj, centre


TIMES = ('Afternoon', 'Morning', 'Dusk')

def build(root, geo_path):
    wmap = read_ini(os.path.join(root, 'WDT.MIX__WDTMAP.INI'))
    out = []
    w = out.append
    w('; ============================================================================')
    w('; World Domination Tour: set rules, set maps and the territory graph')
    w('; Generated by modernization/tools/wdt/gen_wdtrules.py. Edit that script, or edit')
    w('; this file directly: a key in a territory section overrides its profile.')
    w(';')
    w('; Territory names, positions and adjacency come from the original WDT.MIX. The')
    w('; original per-territory battle settings lived on the Westwood Online server and')
    w('; were lost with it, so the profiles and assignments below are new.')
    w(';')
    w('; Applied by the engine today: TechLevel, Credits, UnitCount, Bases, MCVRedeploy,')
    w('; Crates, ShortGame, FogOfWar, TiberiumCreatures, BlueTiberium, Veinholes,')
    w('; IonStorms (None = off, anything else = on), Players, Width, Height, Biome, Time,')
    w('; Seed and the terrain amounts, plus Start and Adjacent for the front.')
    w('; AllowMCV=no forbids building an MCV; Superweapons=no forbids superweapon')
    w('; powers and the buildings that only grant one. Bases=no forces ShortGame off, since a side that starts')
    w('; with no buildings and no MCV would otherwise lose on the first frame.')
    w('; Read and kept for the loadout milestones, not applied yet: LoadoutBudget,')
    w('; Capital.')
    w('; ============================================================================')
    w('')
    w('[Tour]')
    w('; Contested territories a new cycle opens with, and the most the front holds.')
    w('FrontSize=%d' % FRONT_SIZE)
    w('; yes = every territory is a set map: its seed and settings cannot be changed in')
    w('; the map preview. no = the player may reroll the battlefield.')
    w('LockMap=yes')
    w('')
    w('[Maps]')
    for name, c in CONTINENTS.items():
        w('%d=%s' % (c['id'], name))
    w('')
    w('[Profiles]')
    for n, p in enumerate(PROFILES):
        w('%d=%s' % (n, p))
    w('')
    for pname, p in PROFILES.items():
        w('[%s]' % pname)
        for k, v in p.items():
            w('%s=%s' % (k, v))
        w('')

    report = []
    for name, c in CONTINENTS.items():
        if c.get('geo'):
            from snap_wdt_map import ASIA
            adj, centre = geo_neighbours(geo_path)
            # Longitude right and latitude up, as the click maps' x right and y down.
            targets = [(centre[t][1], -centre[t][0]) for t in range(30)]
            names = [n for n, _ in ASIA]
        else:
            px = load(os.path.join(root, c['click']))
            adj, dist = neighbours(px, GAP)
            targets = [tuple(int(v) for v in wmap['%s%02d' % (name, t)]['Target'].split(',')) for t in range(30)]
            names = [wmap['%s%02d' % (name, t)]['Name'] for t in range(30)]
        proj = [c['axis'][0] * x + c['axis'][1] * y for x, y in targets]
        order = sorted(range(30), key=lambda t: proj[t])
        side = {}
        for rank, t in enumerate(order):
            side[t] = 'GDI' if rank < 15 else 'Nod'
        median = (proj[order[14]] + proj[order[15]]) / 2.0
        border = [t for t in range(30) if t not in c['capital'] and any(side[u] != side[t] for u in adj[t])]
        border.sort(key=lambda t: abs(proj[t] - median))
        # Two from each side, so neither starts the cycle already pushed back.
        front = [t for t in border if side[t] == 'GDI'][:FRONT_SIZE // 2] + [t for t in border if side[t] == 'Nod'][:FRONT_SIZE - FRONT_SIZE // 2]
        assert side[c['capital'][0]] == 'GDI' and side[c['capital'][1]] == 'Nod', name
        # The graph must be one piece or a side could be stranded.
        seen = {0}; todo = [0]
        while todo:
            for u in adj[todo.pop()]:
                if u not in seen: seen.add(u); todo.append(u)
        assert len(seen) == 30, (name, sorted(set(range(30)) - seen))

        w('; ----------------------------------------------------------------------------')
        w('; %s' % name)
        w('; ----------------------------------------------------------------------------')
        for t in range(30):
            sec = '%s%02d' % (name, t)
            tname = names[t]
            prof = 'RULE_BORDER_SKIRMISH'
            for pn, members in c['profile'].items():
                if t in members: prof = pn
            capital = t in c['capital']
            if capital: prof = 'RULE_CAPITAL_SIEGE'
            biome = 'Temperate'
            for bn, members in c['biome'].items():
                if t in members: biome = bn
            if prof == 'RULE_MUTATED_HAZARD': biome = 'Mutated'
            if prof == 'RULE_ION_BLACKOUT':
                time = 'Night' if t % 2 == 0 else 'Dusk'
            else:
                time = TIMES[t % 3]
            coast = t in c['coast']
            hills, cliffs, veg, water = 40, 35, 45, (65 if coast else 30)
            if biome == 'Desert': hills, veg, water = 45, 15, (45 if coast else 10)
            elif biome == 'Tundra': hills, veg = 55, 25
            elif biome == 'Taiga': hills, cliffs, veg = 70, 60, 55
            small = prof in ('RULE_LOWTECH_RECON', 'RULE_STRIKE_FORCE_NO_MCV')
            w('[%s]' % sec)
            w('Name=%s' % tname)
            w('Profile=%s' % prof)
            w('Start=%s' % ('Contested' if t in front else side[t]))
            w('Adjacent=%s' % ','.join(str(u) for u in adj[t]))
            if capital: w('Capital=yes')
            w('Seed=%d' % (20000 + c['id'] * 1000 + t * 37 + 11))
            if not capital:
                w('Players=2')
                w('Width=%d' % (1 if small else 2))
                w('Height=1')
            if prof != 'RULE_MUTATED_HAZARD': w('Biome=%s' % biome)
            w('Time=%s' % time)
            w('Water=%d' % water)
            w('Hills=%d' % hills)
            w('Cliffs=%d' % cliffs)
            w('Vegetation=%d' % veg)
            w('')
            report.append((name, t, tname, prof, side[t] if t not in front else 'Contested', adj[t]))
    return '\r\n'.join(out) + '\r\n', report

if __name__ == '__main__':
    text, report = build(sys.argv[1], sys.argv[2])
    for path in sys.argv[3:]:
        open(path, 'wb').write(text.encode('latin-1'))
        print('wrote', path, len(text))
    for name in CONTINENTS:
        rows = [r for r in report if r[0] == name]
        print(name, 'GDI', sum(r[4] == 'GDI' for r in rows), 'Nod', sum(r[4] == 'Nod' for r in rows),
              'front', [(r[1], r[2]) for r in rows if r[4] == 'Contested'])
        print('  profiles', dict(collections.Counter(r[3] for r in rows)))
