"""Builds WDTRULES.INI: the rule profiles, set-map seeds, start sides and adjacency
graph for the World Domination Tour's 60 original territories.

Sources: the territory names and map positions from the original WDTMAP.INI, and the
adjacency measured from the original click maps (see wdt_adjacency.py). East Asia, the
Red Alert 2 tour's third theatre, has no click map in the game files: its names come from
snap_wdt_map.py (the C&C wiki's list) and its positions and adjacency from its outlines
in WDTMAP_V2.TXT. Everything else here (which profile a territory gets, its biome, its
seed) is new design data; the Westwood Online server that held the real per-territory
settings is gone.

Wave 3300 (the tour at global scale): the nine province-built theatres of theatres/world.json come from their
tables (theatres/<Token>.py, see theatres/README.md) and their outlines in WDTMAP_V2.TXT (build_world_map.py), and
every territory section of all twelve theatres gains CommanderGDI=, CommanderNod=, Style= and Challenge= by the rules
below (POOL, STYLE_RULE, commanders()). Everything else in the three original theatres' sections is as before.

Usage: python gen_wdtrules.py <work_wdt dir> <WDTMAP_V2.TXT> <out WDTRULES.INI> [more out paths]
           [--tokens T1,T2|none] [--tables DIR] [--no-new-keys] [--theatres-section] [--allow-partial]
  --tokens: the new theatres to write (default: every theatre of world.json whose table exists)
  --no-new-keys: leave out the keys of parts C and H (CommanderGDI, CommanderNod, Style, Challenge)
  --theatres-section: write [Theatres] (<map id>=<Token>,<name on screen>,<code>)
  --allow-partial: accept a table with fewer than 30 territories (tests of the tools only)
"""
import sys, os, re, collections, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wdt_adjacency import load, neighbours

# ------------------------------------------------------------------------------------------------------------------
# Challenges (wave 3300 part H): one optional objective per territory battle. Part H owns this table: drop a type or
# change a number here and regenerate. Columns: type -> (text on screen, what the number counts or None, hardness
# (the two capitals of a theatre take the hardest that fits), number per profile in PROFILE_COLUMNS order; None = the
# type is not given under that profile, '-' = the type fits and takes no number). The engine's table is
# code/wdtchallenge.h (WDT_CHALLENGE_INFO): names, texts and which take a number must agree with this one.
# Every type is judged when the battle ends from figures a saved game carries (house counters, the scenario clock,
# veterancy), so a battle saved and loaded part way is judged alike. Part H dropped Decapitate, Capture,
# HarvesterHunt, CrateRun and Conventional (each needs a live event no save keeps), reworded Elite to the units alive
# at the end, and added Exchange (kills against losses).
# "Only where": IronWall, GroundWar, NoDefences, Frugal and Tycoon need Bases=yes (not Strike Force). GroundWar also
# needs aircraft: none is buildable below TechLevel=5 in the stock rules (ORCA and APACHE are 5), so not Low-Tech
# Recon. KillCount is not given to Strike Force: the enemy has only its starting army and every unit must die to win,
# so a number is met by any win or by none. IronWall is not given to Capital Siege: two enemies with superweapons.
# challenge_number() checks the rule keys as well.
# ------------------------------------------------------------------------------------------------------------------
PROFILE_COLUMNS = ('RULE_STRIKE_FORCE_NO_MCV', 'RULE_LOWTECH_RECON', 'RULE_BORDER_SKIRMISH', 'RULE_ION_BLACKOUT',
                   'RULE_MUTATED_HAZARD', 'RULE_CAPITAL_SIEGE')
POOL = collections.OrderedDict([
    #                text                                                   number          hard  Strike LowTec Border  IonBl  Mutate Capital
    ('Blitz',         ('WIN WITHIN n MINUTES',                               'game minutes', 7, (12,    15,    18,     25,    22,    35))),
    ('IronWall',      ('LOSE NO STRUCTURE',                                  None,           9, (None,  '-',   '-',    '-',   '-',   None))),
    ('FewLosses',     ('LOSE NO MORE THAN n UNITS',                          'units',        6, (4,     10,    12,     12,    12,    25))),
    ('KillCount',     ('DESTROY n ENEMY UNITS',                              'units',        2, (None,  20,    25,     25,    25,    50))),
    ('Exchange',      ('DESTROY n ENEMY UNITS FOR EACH ONE LOST',            'ratio',        5, (2,     3,     3,      3,     3,     2))),
    ('GroundWar',     ('BUILD NO AIRCRAFT',                                  None,           3, (None,  None,  '-',    '-',   '-',   '-'))),
    ('NoDefences',    ('BUILD NO BASE DEFENCES',                             None,           5, (None,  '-',   '-',    '-',   '-',   '-'))),
    ('Frugal',        ('BUILD NO MORE THAN n STRUCTURES',                    'structures',   5, (None,  10,    12,     14,    12,    18))),
    ('Tycoon',        ('HARVEST n CREDITS',                                  'credits',      3, (None,  10000, 15000,  15000, 20000, 25000))),
    ('Elite',         ('END WITH n ELITE UNITS',                             'units',        3, (3,     2,     3,      3,     3,     5))),
])
POOL_NEEDS = {'IronWall': ('Bases', 'yes'), 'GroundWar': ('Bases', 'yes'), 'NoDefences': ('Bases', 'yes'),
              'Frugal': ('Bases', 'yes'), 'Tycoon': ('Bases', 'yes')}
CHALLENGE_MAX_PER_THEATRE = 4

# Playing styles (part C) by profile; inside a theatre the k-th territory of a profile (in index order) takes
# entry k modulo the list's length. Names as aipersonality.cpp (AIPersonalityIndex order).
STYLE_RULE = {
    'RULE_CAPITAL_SIEGE': ('Steamroller',),
    'RULE_ION_BLACKOUT': ('Turtle',),
    'RULE_STRIKE_FORCE_NO_MCV': ('Rusher', 'Guerrilla'),
    'RULE_LOWTECH_RECON': ('Guerrilla', 'Rusher'),
    'RULE_MUTATED_HAZARD': ('Guerrilla', 'Steamroller'),
    'RULE_BORDER_SKIRMISH': ('Balanced', 'Balanced', 'Urbanist', 'Balanced', 'Turtle'),
}
STYLES = ('Balanced', 'Rusher', 'Turtle', 'Guerrilla', 'Steamroller', 'Urbanist')
# The roster of code/aiprofile.h Default_Commander_Name.
GDI_COMMANDERS = ('Col. Traynor', 'Cdr. Mercer', 'Maj. Novak', 'Col. Sundiata', 'Lt. Col. Reyes', 'Cdr. Halvorsen')
NOD_COMMANDERS = ('Brother Malachi', 'Sister Vesper', 'Brother Drakov', 'Cdr. Gideon', 'Sub-Cdr. Kael', 'Gen. Moros')
THEATRES_SECTION = False   # [Theatres] is written only if the engine asks (the Contract) or with --theatres-section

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


def _crc(text):
    return zlib.crc32(text.encode('utf-8')) & 0xffffffff


def challenge_number(ctype, profile):
    """The number a challenge type takes under a profile: an int, '-' (fits, no number) or None (does not fit)."""
    if ctype not in POOL or profile not in PROFILE_COLUMNS:
        return None
    v = POOL[ctype][3][PROFILE_COLUMNS.index(profile)]
    if v is None:
        return None
    need = POOL_NEEDS.get(ctype)
    if need and str(PROFILES[profile].get(need[0], 'no')) != need[1]:
        return None
    return v


def check_challenge(value, profile):
    """A table's Challenge value: (error message or '', fits the profile)."""
    parts = [p.strip() for p in str(value).split(',')]
    ctype = parts[0]
    if ctype not in POOL:
        return ('unknown type (the pool: %s)' % ', '.join(POOL), False)
    has_number = POOL[ctype][1] is not None
    if len(parts) > 2 or (len(parts) == 2 and not has_number):
        return ('%s takes %s' % (ctype, 'one number' if has_number else 'no number'), False)
    if len(parts) == 2 and not parts[1].isdigit():
        return ('the number must be a whole number', False)
    return ('', challenge_number(ctype, profile) is not None)


def format_challenge(value, profile):
    parts = [p.strip() for p in str(value).split(',')]
    if len(parts) == 2 or POOL[parts[0]][1] is None:
        return ','.join(parts)
    n = challenge_number(parts[0], profile)
    return '%s,%s' % (parts[0], n if n not in (None, '-') else POOL[parts[0]][3][2])


def assign_extras(part, token, profiles, adj, capitals, fixed):
    """CommanderGDI, CommanderNod, Style and Challenge for every territory of one theatre, by fixed rules (no
    randomness); fixed[t] holds a table's own keys, which win.

    Commanders: theatre part k has the senior GDI commander GDI_COMMANDERS[k % 6] and the senior Nod commander
    NOD_COMMANDERS[(k + 1 + k // 6) % 6]. A side's senior holds its capital and the territories next to it, and leads
    the assault on the other side's capital (both capitals name both seniors); any other territory
    d >= 2 steps from that side's capital takes the side's other five commanders in roster order after the senior,
    the ((d - 2) mod 5)-th: the deeper behind the front, the more senior the hand.
    Styles: STYLE_RULE by profile, the k-th territory of a profile taking entry k.
    Challenges: the GDI capital takes the hardest type that fits Capital Siege and the Nod capital the next hardest
    (alternating with the theatre's part); every other territory, in index order, takes among the types that fit its
    profile and are used fewer than CHALLENGE_MAX_PER_THEATRE times in the theatre, one that no neighbour has where
    possible, the least used, ties broken by a fixed hash of (token, index, type)."""
    n = len(profiles)
    out = [dict() for _ in range(n)]
    senior = (part % 6, (part + 1 + part // 6) % 6)
    for s, roster, key in ((0, GDI_COMMANDERS, 'CommanderGDI'), (1, NOD_COMMANDERS, 'CommanderNod')):
        cap = capitals[s]
        depth = {cap: 0}
        todo = [cap]
        while todo:
            nxt = []
            for t in todo:
                for u in adj[t]:
                    if u not in depth:
                        depth[u] = depth[t] + 1
                        nxt.append(u)
            todo = nxt
        others = [roster[(senior[s] + j) % 6] for j in range(1, 6)]
        for t in range(n):
            d = depth.get(t, 99)
            out[t][key] = roster[senior[s]] if d <= 1 or t in capitals else others[(d - 2) % 5]
    count = collections.Counter()
    for t in range(n):
        rule = STYLE_RULE[profiles[t]]
        out[t]['Style'] = rule[count[profiles[t]] % len(rule)]
        count[profiles[t]] += 1
    used = collections.Counter()
    chal = {}
    for t in range(n):
        if fixed[t].get('Challenge'):
            chal[t] = format_challenge(fixed[t]['Challenge'], profiles[t])
            used[chal[t].split(',')[0]] += 1
    hard = sorted((c for c in POOL if challenge_number(c, 'RULE_CAPITAL_SIEGE') is not None), key=lambda c: (-POOL[c][2], c))
    for s, cap in enumerate(capitals):
        if cap in chal:
            continue
        pick = [c for c in hard if used[c] < CHALLENGE_MAX_PER_THEATRE and c not in [chal.get(x, '').split(',')[0] for x in capitals]]
        c = pick[(s + part) % 2] if len(pick) > 1 else pick[0]
        chal[cap] = format_challenge(c, profiles[cap])
        used[c] += 1
    for t in range(n):
        if t in chal:
            continue
        fit = [c for c in POOL if challenge_number(c, profiles[t]) is not None]
        free = [c for c in fit if used[c] < CHALLENGE_MAX_PER_THEATRE] or fit
        near = {chal[u].split(',')[0] for u in adj[t] if u in chal}
        best = [c for c in free if c not in near] or free
        c = min(best, key=lambda c: (used[c], _crc('%s:%d:%s' % (token, t, c))))
        chal[t] = format_challenge(c, profiles[t])
        used[c] += 1
    for t in range(n):
        out[t]['Challenge'] = chal[t]
        for k in ('CommanderGDI', 'CommanderNod', 'Style'):
            if fixed[t].get(k):
                out[t][k] = fixed[t][k]
    return out


def write_section(w, sec, tname, prof, start, adj_t, capital, seed, biome, time, coast, extra):
    hills, cliffs, veg, water = 40, 35, 45, (65 if coast else 30)
    if biome == 'Desert': hills, veg, water = 45, 15, (45 if coast else 10)
    elif biome == 'Tundra': hills, veg = 55, 25
    elif biome == 'Taiga': hills, cliffs, veg = 70, 60, 55
    small = prof in ('RULE_LOWTECH_RECON', 'RULE_STRIKE_FORCE_NO_MCV')
    w('[%s]' % sec)
    w('Name=%s' % tname)
    w('Profile=%s' % prof)
    w('Start=%s' % start)
    w('Adjacent=%s' % ','.join(str(u) for u in adj_t))
    if capital: w('Capital=yes')
    w('Seed=%d' % seed)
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
    if extra:
        for k in ('CommanderGDI', 'CommanderNod', 'Style', 'Challenge'):
            w('%s=%s' % (k, extra[k]))
    w('')


def time_of(prof, t):
    if prof == 'RULE_ION_BLACKOUT':
        return 'Night' if t % 2 == 0 else 'Dusk'
    return TIMES[t % 3]


def original_theatre(root, geo_path, name, c, wmap):
    """The three original theatres as before: (names, adj, side, front, profiles, biomes, coast)."""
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
    profiles, biomes, coast = [], [], []
    for t in range(30):
        prof = 'RULE_BORDER_SKIRMISH'
        for pn, members in c['profile'].items():
            if t in members: prof = pn
        if t in c['capital']: prof = 'RULE_CAPITAL_SIEGE'
        biome = 'Temperate'
        for bn, members in c['biome'].items():
            if t in members: biome = bn
        if prof == 'RULE_MUTATED_HAZARD': biome = 'Mutated'
        profiles.append(prof)
        biomes.append(biome)
        coast.append(t in c['coast'])
    return dict(names=names, adj={t: list(adj[t]) for t in range(30)}, side=side, front=front, profiles=profiles,
                biomes=biomes, coast=coast, capitals=c['capital'], id=c['id'], fixed=[{} for _ in range(30)])


def province_theatre(entry, geo, tables, allow_partial):
    """A province-built theatre from its table and its outlines in the map file."""
    import theatre_lib as tl
    token = entry['token']
    table = tl.load_table(token, tables)
    n = len(table['territories'])
    if n != 30 and not allow_partial:
        raise SystemExit('%s: the table has %d territories (30 wanted; theatre_check.py)' % (token, n))
    missing = [t for t in range(n) if (token, t) not in geo]
    if missing:
        raise SystemExit('%s: territories %s are not in the map file (run build_world_map.py first)' % (token, missing))
    shapes = [tl.rings_to_shape(geo[(token, t)]['rings']) for t in range(n)]
    reticles = [(geo[(token, t)]['lat'], geo[(token, t)]['lon']) for t in range(n)]
    dom = tl.domain(token)
    adj, dist = tl.neighbours(shapes, table, tl.wraps(dom))
    side, front, proj = tl.sides(table, reticles, adj, dom['cut'])
    caps = table['capitals']
    if not allow_partial:
        assert side[caps[0]] == 'GDI' and side[caps[1]] == 'Nod', token
        assert len(tl.components(adj, range(n))) == 1, (token, tl.components(adj, range(n)))
    land = tl.natural_data()['land']
    profiles, biomes, coast, names, fixed = [], [], [], [], []
    for t, ter in enumerate(table['territories']):
        prof = tl.profile_of(table, t)
        profiles.append(prof)
        biomes.append('Mutated' if prof == 'RULE_MUTATED_HAZARD' else ter['biome'])
        if 'coast' in ter['keys']:
            coast.append(bool(ter['keys']['coast']))
        else:
            # Coast: more than 100 km2 of water (sea or a large lake) within about 5 km of the territory.
            import shapely
            g = shapes[t]
            band = g.buffer(0.05).difference(g) if not g.is_empty else g
            if band.is_empty:
                coast.append(False)
            else:
                x0, y0, x1, y1 = band.bounds
                wet = band.difference(shapely.clip_by_rect(land, x0, y0, x1, y1))
                coast.append(tl.area_km2(wet) > 100.0)
        names.append(ter['name'])
        fixed.append(ter['keys'])
    return dict(names=names, adj=adj, side=side, front=front, profiles=profiles, biomes=biomes, coast=coast,
                capitals=caps, id=entry['id'], fixed=fixed)


def build(root, geo_path, tokens=None, tables=None, new_keys=True, theatres_section=None, allow_partial=False):
    wmap = read_ini(os.path.join(root, 'WDT.MIX__WDTMAP.INI'))
    theatres = collections.OrderedDict()
    for name, c in CONTINENTS.items():
        theatres[name] = original_theatre(root, geo_path, name, c, wmap)
    world = None
    if tokens is None or tokens:
        import theatre_lib as tl
        world = tl.load_world()
        geo = tl.read_map(geo_path)
        for entry in world['theatres']:
            if entry['source'] != 'provinces':
                continue
            tok = entry['token']
            if tokens is None and not os.path.exists(tl.table_path(tok, tables)):
                continue
            if tokens is not None and tok not in tokens:
                continue
            theatres[tok] = province_theatre(entry, geo, tables, allow_partial)
    parts = {}
    if world is None:
        import json
        world = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'theatres', 'world.json'), encoding='utf-8'))
    for entry in world['theatres']:
        parts[entry['token']] = entry
    if new_keys:
        for name, th in theatres.items():
            th['extra'] = assign_extras(parts[name]['part'], name, th['profiles'], th['adj'], th['capitals'], th['fixed'])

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
    for name, th in theatres.items():
        w('%d=%s' % (th['id'], name))
    w('')
    if theatres_section if theatres_section is not None else THEATRES_SECTION:
        w('[Theatres]')
        w('; map id = token, name on screen, two-letter code')
        for name in theatres:
            e = parts[name]
            w('%d=%s,%s,%s' % (e['id'], name, e['name'], e['code']))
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
    for name, th in theatres.items():
        w('; ----------------------------------------------------------------------------')
        w('; %s' % name)
        w('; ----------------------------------------------------------------------------')
        for t in range(len(th['names'])):
            prof = th['profiles'][t]
            capital = t in th['capitals']
            start = 'Contested' if t in th['front'] else th['side'][t]
            write_section(w, '%s%02d' % (name, t), th['names'][t], prof, start, th['adj'][t], capital,
                          20000 + th['id'] * 1000 + t * 37 + 11, th['biomes'][t], time_of(prof, t), th['coast'][t],
                          th['extra'][t] if new_keys else None)
            report.append((name, t, th['names'][t], prof, start, th['adj'][t], th['extra'][t] if new_keys else {}))
    return '\r\n'.join(out) + '\r\n', report


if __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(usage=__doc__)
    ap.add_argument('root')
    ap.add_argument('geo')
    ap.add_argument('out', nargs='+')
    ap.add_argument('--tokens', help='comma list of new theatres, or none')
    ap.add_argument('--tables')
    ap.add_argument('--no-new-keys', action='store_true')
    ap.add_argument('--theatres-section', action='store_true', default=None)
    ap.add_argument('--allow-partial', action='store_true')
    a = ap.parse_args()
    tokens = None if a.tokens is None else ([] if a.tokens == 'none' else a.tokens.split(','))
    text, report = build(a.root, a.geo, tokens, a.tables, not a.no_new_keys, a.theatres_section, a.allow_partial)
    for path in a.out:
        open(path, 'wb').write(text.encode('latin-1'))
        print('wrote', path, len(text))
    for name in collections.OrderedDict((r[0], 1) for r in report):
        rows = [r for r in report if r[0] == name]
        print(name, 'GDI', sum(r[4] == 'GDI' for r in rows), 'Nod', sum(r[4] == 'Nod' for r in rows),
              'front', [(r[1], r[2]) for r in rows if r[4] == 'Contested'])
        print('  profiles', dict(collections.Counter(r[3] for r in rows)))
        if rows and rows[0][6]:
            print('  challenges', dict(collections.Counter(r[6]['Challenge'].split(',')[0] for r in rows)))
            print('  styles', dict(collections.Counter(r[6]['Style'] for r in rows)))
