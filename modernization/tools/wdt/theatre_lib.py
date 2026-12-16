"""Shared code of the province-built World Domination Tour theatres (wave 3300).

The world partition is theatres/world.json; each new theatre's table is theatres/<Token>.py (format: theatres/README.md).
Used by theatre_atoms.py, theatre_check.py, build_world_map.py and gen_wdtrules.py.

Geometry is (lon, lat) in degrees as Natural Earth gives it, every longitude in [-180, 180]. Areas are computed on a
sinusoidal (equal-area) plane, distances between geometries as great-circle distances between their nearest points.

Environment: TERRITORY_PYLIB (shapely, scipy, scikit-image, pyshp), WDT_SCRATCH (default <WORK>/_scratch/wdtworld-3300;
caches in cache/, pictures in check/), WDT_ORIGINAL_MAP (default tools/wdt/original/WDTMAP_V2_90.TXT, else <GAME>/Shell/WDTMAP_V2.TXT: the three original
theatres, never written), WDT_TABLES (default theatres/ beside this file).
"""
import ast
import collections
import difflib
import hashlib
import json
import math
import os
import pickle
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'territories'))
sys.path.insert(0, os.path.join(HERE, '..'))
from tcommon import *          # noqa: E402,F401  (sets up TERRITORY_PYLIB)
import natural                 # noqa: E402
import numpy as np             # noqa: E402
import shapely                 # noqa: E402
from shapely.geometry import MultiPolygon, Point, Polygon, box   # noqa: E402
from shapely.ops import nearest_points, unary_union   # noqa: E402
try:
    import sunpaths            # noqa: E402
    _GAME, _WORK, _DEV = sunpaths.GAME, sunpaths.WORK, sunpaths.DEV
except ImportError:            # pragma: no cover
    _GAME, _WORK, _DEV = 'C:/Westwood/SUN', 'F:/SUN-DEV/work', 'F:/SUN-DEV'

R_KM = 6371.0088
WORLD_JSON = os.path.join(HERE, 'theatres', 'world.json')
TABLES = os.environ.get('WDT_TABLES') or os.path.join(HERE, 'theatres')
SCRATCH = os.environ.get('WDT_SCRATCH') or os.path.join(_WORK, '_scratch', 'wdtworld-3300')
# The 90-territory map file of release 26.12.16 is kept beside the tools, because the game folder's copy becomes the
# 360-territory file once the world tour is installed (2026-12-15).
_KEPT_MAP = os.path.join(HERE, 'original', 'WDTMAP_V2_90.TXT')
ORIGINAL_MAP = os.environ.get('WDT_ORIGINAL_MAP') or (_KEPT_MAP if os.path.exists(_KEPT_MAP) else os.path.join(_GAME, 'Shell', 'WDTMAP_V2.TXT'))
ORIGINAL_RULES = os.path.join(_DEV, 'game-src', 'EXPAND99', 'WDTRULES.INI')
ORIGINAL_TOKENS = ('NorthAmerica', 'Europe', 'Asia')
CACHE_VERSION = 3

BIOMES = ('Temperate', 'Desert', 'Tundra', 'Taiga')
PROFILE_MIX = collections.OrderedDict([
    ('RULE_STRIKE_FORCE_NO_MCV', 4), ('RULE_ION_BLACKOUT', 4), ('RULE_MUTATED_HAZARD', 3), ('RULE_LOWTECH_RECON', 7)])
CAPITAL_PROFILE = 'RULE_CAPITAL_SIEGE'
DEFAULT_PROFILE = 'RULE_BORDER_SKIRMISH'
STYLES = ('Balanced', 'Rusher', 'Turtle', 'Guerrilla', 'Steamroller', 'Urbanist')   # aipersonality.cpp, AIPersonalityIndex order
GDI_COMMANDERS = ('Col. Traynor', 'Cdr. Mercer', 'Maj. Novak', 'Col. Sundiata', 'Lt. Col. Reyes', 'Cdr. Halvorsen')
NOD_COMMANDERS = ('Brother Malachi', 'Sister Vesper', 'Brother Drakov', 'Cdr. Gideon', 'Sub-Cdr. Kael', 'Gen. Moros')

TERRITORIES = 30
NAME_MAX = 20
TOUCH_KM = 30.0            # outlines this close are neighbours (gen_wdtrules.py GEO_TOUCH_KM)
SEA_KM = 400.0             # default sea-link distance (gen_wdtrules.py GEO_SEA_KM)
SEA_LINKS = 3              # an island links to up to this many nearest territories within the sea-link distance
MIN_TERRITORY_KM2 = 5000.0
UNCLAIMED_MAX_KM2 = 2000.0
MAX_NEIGHBOURS = 12        # WDT_RULES_VIEW_MAX_ADJACENT
FRONT_SIZE = 4
MIN_PIECE_KM2 = 100.0      # build: smaller islands of a new territory are dropped (East Asia: 25 km2)


# ------------------------------------------------------------------------------------------------ measures

def _sinusoidal(c):
    out = np.empty_like(c)
    lat = np.radians(c[:, 1])
    out[:, 0] = np.radians(c[:, 0]) * R_KM * np.cos(lat)
    out[:, 1] = lat * R_KM
    return out


def area_km2(g):
    """Area of a (lon, lat) geometry in km2 (equal-area sinusoidal plane)."""
    if g is None or g.is_empty:
        return 0.0
    return float(shapely.transform(g, _sinusoidal).area)


def gc_km(lon1, lat1, lon2, lat2):
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dl = math.radians(lon2 - lon1)
    a = math.sin((p2 - p1) / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * R_KM * math.asin(min(1.0, math.sqrt(a)))


def shift(g, dx):
    return shapely.transform(g, lambda c: c + np.array([dx, 0.0]))


def dist_km(a, b, wrap=False):
    """Great-circle distance between the nearest points of two geometries (across the antimeridian if wrap)."""
    best = None
    for dx in ((0.0, 360.0, -360.0) if wrap else (0.0,)):
        bb = shift(b, dx) if dx else b
        if a.distance(bb) == 0.0:
            return 0.0
        pa, pb = nearest_points(a, bb)
        km = gc_km(pa.x, pa.y, pb.x - dx, pb.y)
        if best is None or km < best:
            best = km
    return best


def polys(g):
    if g is None or g.is_empty:
        return []
    if isinstance(g, Polygon):
        return [g]
    out = []
    for p in getattr(g, 'geoms', []):
        out.extend(polys(p))
    return out


def clean(g):
    """Polygonal part of a geometry, valid."""
    if g is None or g.is_empty:
        return Polygon()
    g = shapely.make_valid(g)
    ps = polys(g)
    if not ps:
        return Polygon()
    return ps[0] if len(ps) == 1 else MultiPolygon(ps)


def representative(g):
    """A reticle: a point inside the largest piece, as (lat, lon)."""
    ps = polys(g)
    if not ps:
        return (0.0, 0.0)
    big = max(ps, key=area_km2)
    p = big.representative_point()
    return (p.y, p.x)


# ------------------------------------------------------------------------------------------------ data

_NE = None


def natural_data():
    global _NE
    if _NE is None:
        _NE = natural.load()
    return _NE


def load_world():
    return json.load(open(WORLD_JSON, encoding='utf-8'))


def theatre_entry(world, token):
    for t in world['theatres']:
        if t['token'] == token:
            return t
    raise SystemExit('unknown theatre token %r (world.json has %s)' % (token, ', '.join(t['token'] for t in world['theatres'])))


def new_tokens(world=None):
    world = world or load_world()
    return [t['token'] for t in world['theatres'] if t['source'] == 'provinces']


def atom_owners(world, atoms):
    """For every Natural Earth atom: the token of the theatre whose domain holds it, 'outside', or '' (an original
    theatre's country: what it covers is original, the rest is nobody's)."""
    prov = {}
    whole = {}
    for t in world['theatres']:
        for c in t.get('countries', []):
            whole[c] = t['token']
        for c, p in t.get('provinces', []):
            prov[(c, p)] = t['token']
    for c in world['outside']['countries']:
        whole[c] = 'outside'
    for c, p in world['outside']['provinces']:
        prov[(c, p)] = 'outside'
    out = []
    for a in atoms:
        out.append(prov.get((a['adm0'], a['name'])) or whole.get(a['adm0'], ''))
    return out


def read_map(path=None):
    """Territories of a WDTMAP_V2.TXT: {(token, index): dict(lat, lon, rings=[(N,2) lat/lon arrays])}, in file order."""
    ter = collections.OrderedDict()
    for ln in open(path or ORIGINAL_MAP):
        w = ln.split()
        if not w or w[0].startswith('#'):
            continue
        key = (w[1], int(w[2]))
        d = ter.setdefault(key, dict(lat=0.0, lon=0.0, rings=[]))
        if w[0] == 'territory':
            d['lat'], d['lon'] = float(w[3]), float(w[4])
        elif w[0] == 'ring':
            d['rings'].append(np.array([float(x) for x in w[3:]]).reshape(-1, 2))
    return ter


def rings_to_shape(rings):
    """Even-odd rings (lat, lon) to a (lon, lat) geometry."""
    g = None
    for r in rings:
        p = Polygon([(lo, la) for la, lo in r]).buffer(0)
        g = p if g is None else g.symmetric_difference(p)
    return clean(g) if g is not None else Polygon()


def _file_key(path):
    st = os.stat(path)
    return '%s:%d:%d' % (os.path.abspath(path), st.st_size, int(st.st_mtime))


def _cache(name, key, make):
    os.makedirs(os.path.join(SCRATCH, 'cache'), exist_ok=True)
    path = os.path.join(SCRATCH, 'cache', name + '.pkl')
    if os.path.exists(path):
        try:
            k, v = pickle.load(open(path, 'rb'))
            if k == key:
                return v
        except Exception:
            pass
    v = make()
    pickle.dump((key, v), open(path + '.tmp', 'wb'))
    os.replace(path + '.tmp', path)
    return v


def originals():
    """The 90 original territories: dict(shapes={(token, i): geometry}, names={(token, i): name}, union=geometry)."""
    def make():
        ter = read_map(ORIGINAL_MAP)
        shapes = collections.OrderedDict()
        for key, d in ter.items():
            if key[0] in ORIGINAL_TOKENS:
                shapes[key] = rings_to_shape(d['rings'])
        return dict(shapes=shapes, union=unary_union(list(shapes.values())),
                    reticles={k: (d['lat'], d['lon']) for k, d in ter.items() if k[0] in ORIGINAL_TOKENS})
    o = _cache('originals', (CACHE_VERSION, _file_key(ORIGINAL_MAP)), make)
    o['names'] = original_names()
    return o


def original_names():
    """The 90 existing territory names, from the rule file's sections (the same as code/worlddom.cpp's tables)."""
    names = {}
    sec = None
    if os.path.exists(ORIGINAL_RULES):
        for line in open(ORIGINAL_RULES, 'rb').read().decode('latin-1').splitlines():
            line = line.split(';', 1)[0].strip()
            if line.startswith('['):
                sec = line[1:line.find(']')]
            elif sec and line.startswith('Name='):
                for tok in ORIGINAL_TOKENS:
                    if sec.startswith(tok) and sec[len(tok):].isdigit():
                        names[(tok, int(sec[len(tok):]))] = line[5:].strip()
    return names


def _world_key():
    return hashlib.sha1(open(WORLD_JSON, 'rb').read()).hexdigest()


def domain(token):
    """The provinces of a new theatre: list of dict(i, adm0, adm0name, name, code, rest, land_km2, rest_km2, covered,
    lat, lon) sorted by country then north to south; rest = the province on 1:10m land minus the original theatres.
    Also dict 'cut': the longitude where the theatre's longitudes are unwrapped (see unwrap())."""
    def make():
        world = load_world()
        theatre_entry(world, token)
        data = natural_data()
        atoms = data['atoms']
        owner = atom_owners(world, atoms)
        orig = originals()
        tree = shapely.STRtree(list(orig['shapes'].values()))
        oshapes = list(orig['shapes'].values())
        land = data['land']
        out = []
        for i, a in enumerate(atoms):
            if owner[i] != token:
                continue
            g = a['geom']
            x0, y0, x1, y1 = g.bounds
            ln = clean(g.intersection(shapely.clip_by_rect(land, x0 - 0.01, y0 - 0.01, x1 + 0.01, y1 + 0.01)))
            hits = [oshapes[j] for j in tree.query(ln)] if not ln.is_empty else []
            rest = clean(ln.difference(unary_union(hits))) if hits else ln
            la, ra = area_km2(ln), area_km2(rest)
            c = g.representative_point()
            out.append(dict(i=i, adm0=a['adm0'], adm0name=a['adm0name'], name=a['name'], code=a['code'], rest=rest,
                            land_km2=la, rest_km2=ra, covered=(1.0 - ra / la) if la > 0 else 0.0, lat=c.y, lon=c.x))
        out.sort(key=lambda d: (d['adm0'], -d['lat'], d['name']))
        return dict(atoms=out, cut=_unwrap_cut([d['rest'] for d in out]))
    return _cache('domain_' + token, (CACHE_VERSION, _world_key(), _file_key(ORIGINAL_MAP)), make)


def _unwrap_cut(geoms):
    """The middle of the widest band of longitude with no land of the theatre: longitudes are unwrapped from there."""
    occ = np.zeros(360, bool)
    for g in geoms:
        for p in polys(g):
            x0, _, x1, _ = p.bounds
            occ[int(math.floor(x0 + 180.0)) % 360:int(math.floor(x1 + 180.0)) % 360 + 1] = True
    if occ.all():
        return -180.0
    best = (0, 0)
    n = 0
    start = 0
    for k in range(720):
        if not occ[k % 360]:
            if n == 0:
                start = k
            n += 1
            if n > best[0]:
                best = (n, start)
        else:
            n = 0
    n, start = best
    return ((start + n / 2.0) % 360.0) - 180.0


def unwrap(lon, cut):
    """Longitude counted continuously from the theatre's cut: across the antimeridian east of 180 counts as more."""
    return cut + ((lon - cut) % 360.0)


def wraps(dom):
    """True if a theatre's longitudes, unwrapped, run past 180 (it lies on both sides of the antimeridian)."""
    cut = dom['cut']
    lo, hi = 1e9, -1e9
    for d in dom['atoms']:
        for p in polys(d['rest']):
            x0, _, x1, _ = p.bounds
            for x in (x0, x1):
                u = unwrap(x, cut)
                lo, hi = min(lo, u), max(hi, u)
    return hi > 180.0 + 1e-6 or lo < -180.0 - 1e-6


# ------------------------------------------------------------------------------------------------ tables

class TableError(Exception):
    pass


def table_path(token, tables=None):
    return os.path.join(tables or TABLES, token + '.py')


def load_table(token, tables=None):
    """Reads theatres/<Token>.py: one assignment THEATRE = {literal}."""
    path = table_path(token, tables)
    src = open(path, encoding='utf-8').read()
    tree = ast.parse(src, path)
    value = None
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and getattr(node.targets[0], 'id', None) == 'THEATRE':
            try:
                value = ast.literal_eval(node.value)
            except ValueError as e:
                raise TableError('%s: THEATRE must be a plain literal (%s, line %d)' % (path, e, getattr(node.value, 'lineno', 0)))
        elif not isinstance(node, ast.Expr):
            raise TableError('%s line %d: only the assignment THEATRE = {...} (and comments) may be in a table' % (path, node.lineno))
    if value is None:
        raise TableError('%s: no THEATRE = {...}' % path)
    return normalise_table(value, path)


def normalise_table(t, path='table'):
    if not isinstance(t, dict):
        raise TableError('%s: THEATRE must be a dict' % path)
    for k in ('token', 'axis', 'capitals', 'profiles', 'territories'):
        if k not in t:
            raise TableError('%s: missing key %r' % (path, k))
    known = {'token', 'axis', 'capitals', 'profiles', 'islands', 'links', 'sea_km', 'territories', 'notes'}
    for k in t:
        if k not in known:
            raise TableError('%s: unknown key %r (known: %s)' % (path, k, ', '.join(sorted(known))))
    out = dict(token=t['token'], axis=tuple(float(v) for v in t['axis']), capitals=tuple(int(v) for v in t['capitals']),
               profiles={k: tuple(int(i) for i in v) for k, v in t['profiles'].items()},
               islands=tuple(int(i) for i in t.get('islands', ())),
               links=tuple((int(a), int(b)) for a, b in t.get('links', ())),
               sea_km=float(t.get('sea_km', SEA_KM)), territories=[], path=path)
    if len(out['axis']) != 2 or len(out['capitals']) != 2:
        raise TableError('%s: axis and capitals take two numbers each' % path)
    for n, row in enumerate(t['territories']):
        if not isinstance(row, (list, tuple)) or len(row) not in (3, 4):
            raise TableError('%s: territory %d must be (name, biome, [selectors]) or (name, biome, [selectors], {keys})' % (path, n))
        name, biome, sels = row[0], row[1], row[2]
        keys = dict(row[3]) if len(row) == 4 else {}
        selectors = []
        for s in sels:
            selectors.append(parse_selector(s, '%s: territory %d (%s)' % (path, n, name)))
        out['territories'].append(dict(name=name, biome=biome, selectors=selectors, keys=keys))
    return out


def parse_selector(s, where):
    if not isinstance(s, (list, tuple)) or len(s) < 2 or not all(isinstance(v, str) for v in s[:2]):
        raise TableError('%s: a selector is (country, province) with an optional cut: %r' % (where, s))
    lat = lon = None
    rest = list(s[2:])
    if len(rest) == 1 and isinstance(rest[0], dict):
        for k in rest[0]:
            if k not in ('lat', 'lon'):
                raise TableError('%s: a cut takes lat and lon only: %r' % (where, s))
        lat, lon = rest[0].get('lat'), rest[0].get('lon')
    elif len(rest) == 2:
        lon = (rest[0], rest[1])      # East Asia's form: (adm0, province, lon_lo, lon_hi)
    elif rest:
        raise TableError('%s: a cut is {"lat": (lo, hi), "lon": (lo, hi)}: %r' % (where, s))
    for rng in (lat, lon):
        if rng is not None and (len(rng) != 2 or not all(v is None or isinstance(v, (int, float)) for v in rng)):
            raise TableError('%s: a cut range is (lo, hi), None for an open end: %r' % (where, s))
    return dict(adm0=s[0], prov=s[1], lat=tuple(lat) if lat else None, lon=tuple(lon) if lon else None, text=repr(tuple(s)))


def cut_boxes(sel):
    """The boxes of a selector's cut (None: no cut). A longitude range with lo > hi runs across the antimeridian."""
    if sel['lat'] is None and sel['lon'] is None:
        return None
    la0, la1 = sel['lat'] or (None, None)
    la0 = -90.0 if la0 is None else float(la0)
    la1 = 90.0 if la1 is None else float(la1)
    lo0, lo1 = sel['lon'] or (None, None)
    lo0 = -180.0 if lo0 is None else float(lo0)
    lo1 = 180.0 if lo1 is None else float(lo1)
    if lo0 <= lo1:
        return [(lo0, la0, lo1, la1)]
    return [(lo0, la0, 180.0, la1), (-180.0, la0, lo1, la1)]


def apply_cut(g, sel):
    boxes = cut_boxes(sel)
    if boxes is None:
        return g
    return clean(unary_union([shapely.clip_by_rect(g, *b) for b in boxes]))


def other_tables(token, tables=None):
    """The other new theatres' tables that exist and load: {token: table}."""
    out = {}
    for tok in new_tokens():
        if tok == token or not os.path.exists(table_path(tok, tables)):
            continue
        try:
            out[tok] = load_table(tok, tables)
        except Exception:
            pass
    return out


def resolve(table, dom, errors):
    """Claims of a table: list per territory of (domain atom, cut piece); appends selector errors to errors."""
    world = load_world()
    by_country = collections.defaultdict(list)
    for d in dom['atoms']:
        by_country[d['adm0']].append(d)
    named = collections.defaultdict(set)
    for ter in table['territories']:
        for s in ter['selectors']:
            if s['prov'] != '*':
                named[s['adm0']].add(s['prov'])
    owner_of = None
    claims = []
    for n, ter in enumerate(table['territories']):
        mine = []
        for s in ter['selectors']:
            cands = by_country.get(s['adm0'], [])
            if s['prov'] == '*':
                hit = [d for d in cands if d['name'] not in named[s['adm0']] and d['code'] not in named[s['adm0']]]
                if not cands:
                    errors.append('territory %d %s: %s: country %s is not in this theatre%s' % (
                        n, ter['name'], s['text'], s['adm0'], _where_is(world, s['adm0'], None)))
                elif not hit:
                    errors.append('territory %d %s: %s takes nothing: every province of %s is named elsewhere in the table' % (
                        n, ter['name'], s['text'], s['adm0']))
            else:
                hit = [d for d in cands if d['name'] == s['prov'] or d['code'] == s['prov']]
                if not hit:
                    if owner_of is None:
                        owner_of = _owner_index(world)
                    near = difflib.get_close_matches(s['prov'], sorted({d['name'] for d in cands}), n=5, cutoff=0.4)
                    elsewhere = owner_of.get((s['adm0'], s['prov']))
                    msg = 'territory %d %s: %s: no such province in this theatre' % (n, ter['name'], s['text'])
                    if elsewhere is not None:
                        msg += ' (it belongs to %s)' % (elsewhere or 'an original theatre\'s country')
                    elif not cands:
                        msg += _where_is(world, s['adm0'], None)
                    if near:
                        msg += '; nearest: ' + ', '.join(repr(x) for x in near)
                    errors.append(msg)
            for d in hit:
                piece = apply_cut(d['rest'], s)
                mine.append((d, piece, s))
        claims.append(mine)
    return claims


def _owner_index(world):
    atoms = natural_data()['atoms']
    own = atom_owners(world, atoms)
    out = {}
    for a, o in zip(atoms, own):
        out[(a['adm0'], a['name'])] = o
        out[(a['adm0'], a['code'])] = o
    return out


def _where_is(world, adm0, prov):
    for t in world['theatres']:
        if adm0 in t.get('countries', []):
            return ' (%s belongs to %s)' % (adm0, t['token'])
    if adm0 in world['outside']['countries']:
        return ' (%s is outside the tour)' % adm0
    for t in world['theatres']:
        if any(c == adm0 for c, p in t.get('provinces', [])):
            return ' (only some provinces of %s are in theatres: %s)' % (adm0, ', '.join(
                '%s %s' % (tt['token'], p) for tt in world['theatres'] for c, p in tt.get('provinces', []) if c == adm0))
    return ' (%s is an original theatre\'s country)' % adm0


def territory_shapes(table, dom, errors, warnings=None):
    """Resolves a table and returns (shapes, claims, unclaimed) with shapes[i] = the union of territory i's pieces."""
    claims = resolve(table, dom, errors)
    shapes = [clean(unary_union([p for _, p, _ in c])) if c else Polygon() for c in claims]
    # Provinces claimed twice.
    per_atom = collections.defaultdict(list)
    for n, c in enumerate(claims):
        for d, piece, s in c:
            per_atom[d['i']].append((n, d, piece, s))
    for lst in per_atom.values():
        for x in range(len(lst)):
            for y in range(x + 1, len(lst)):
                a, b = lst[x], lst[y]
                ov = area_km2(a[2].intersection(b[2])) if a[2].intersects(b[2]) else 0.0
                if ov > 1.0:
                    errors.append('%s %r is claimed twice: territory %d %s by %s and territory %d %s by %s (%.0f km2)' % (
                        a[1]['adm0'], a[1]['name'], a[0], table['territories'][a[0]]['name'], a[3]['text'],
                        b[0], table['territories'][b[0]]['name'], b[3]['text'], ov))
    unclaimed = []
    for d in dom['atoms']:
        if d['rest'].is_empty:
            continue
        mine = [piece for n, dd, piece, s in per_atom.get(d['i'], [])]
        left = d['rest'] if not mine else clean(d['rest'].difference(unary_union(mine)))
        km = area_km2(left)
        if km > 0.5:
            unclaimed.append((km, d, left))
    unclaimed.sort(key=lambda x: -x[0])
    return shapes, claims, unclaimed


def drop_far(g, sea_km, min_km2, wrap=False):
    """Keeps the pieces of g of at least min_km2 that reach its largest piece in hops of at most sea_km.
    Returns (kept geometry, dropped pieces as list of (km2, reason))."""
    ps = polys(g)
    if not ps:
        return Polygon(), []
    ps.sort(key=lambda p: -area_km2(p))
    # An island cut by the antimeridian counts whole: each half adds the area of the halves across 180 it meets.
    eff = {}
    for p in ps:
        x0, y0, x1, y1 = p.bounds
        km = area_km2(p)
        for q in ps:
            if q is p:
                continue
            qx0, qy0, qx1, qy1 = q.bounds
            if ((x1 >= 180.0 and qx0 <= -180.0) or (x0 <= -180.0 and qx1 >= 180.0)) and qy0 <= y1 and y0 <= qy1:
                km += area_km2(q)
        eff[id(p)] = km
    big = [p for p in ps if eff[id(p)] >= min_km2] or ps[:1]
    small = [(area_km2(p), 'under %g km2' % min_km2) for p in ps if p not in big]
    if len(big) == 1:
        return big[0], small
    simp = [p.simplify(0.01) for p in big]
    seen = {0}
    todo = [0]
    while todo:
        k = todo.pop()
        for j in range(len(big)):
            if j not in seen and dist_km(simp[k], simp[j], wrap) <= sea_km:
                seen.add(j)
                todo.append(j)
    keep = [big[j] for j in sorted(seen)]
    far = [(area_km2(big[j]), 'farther than %g km' % sea_km) for j in range(len(big)) if j not in seen]
    return (keep[0] if len(keep) == 1 else MultiPolygon(keep)), small + far


def neighbours(shapes, table, wrap=False, simplify=0.01):
    """Neighbour graph of one theatre: outlines within TOUCH_KM, plus each island's nearest territories (up to
    SEA_LINKS within the table's sea_km, and always the nearest one), plus the table's links. Returns (adj, dist)."""
    n = len(shapes)
    simp = [s.simplify(simplify) if not s.is_empty else s for s in shapes]
    dist = {}
    for a in range(n):
        for b in range(a + 1, n):
            if simp[a].is_empty or simp[b].is_empty:
                d = 1e9
            else:
                d = dist_km(simp[a], simp[b], wrap)
            dist[(a, b)] = dist[(b, a)] = d
    adj = {t: set(u for u in range(n) if u != t and dist[(t, u)] <= TOUCH_KM) for t in range(n)}
    for t in table['islands']:
        if not 0 <= t < n:
            continue
        near = sorted((dist[(t, u)], u) for u in range(n) if u != t)
        for k, (d, u) in enumerate(near[:SEA_LINKS]):
            if (d <= table['sea_km'] or k == 0) and d < 1e9:
                adj[t].add(u)
                adj[u].add(t)
    for a, b in table['links']:
        if 0 <= a < n and 0 <= b < n and a != b:
            adj[a].add(b)
            adj[b].add(a)
    return {t: sorted(v) for t, v in adj.items()}, dist


def components(adj, members):
    members = set(members)
    out = []
    while members:
        s = min(members)
        seen = {s}
        todo = [s]
        while todo:
            for u in adj[todo.pop()]:
                if u in members and u not in seen:
                    seen.add(u)
                    todo.append(u)
        out.append(sorted(seen))
        members -= seen
    return out


def sides(table, reticles, adj, cut):
    """Start sides as gen_wdtrules.py: the axis projection of the reticles split 15/15, the front of four (two from each
    side) from the border territories nearest the median. Returns (side per index, front list, projections)."""
    n = len(reticles)
    ax, ay = table['axis']
    proj = [ax * unwrap(lon, cut) + ay * (-lat) for lat, lon in reticles]
    order = sorted(range(n), key=lambda t: proj[t])
    side = {t: ('GDI' if rank < n // 2 else 'Nod') for rank, t in enumerate(order)}
    if n < 2:
        return side, [], proj
    median = (proj[order[n // 2 - 1]] + proj[order[n // 2]]) / 2.0
    caps = table['capitals']
    border = [t for t in range(n) if t not in caps and any(side[u] != side[t] for u in adj[t])]
    border.sort(key=lambda t: abs(proj[t] - median))
    front = [t for t in border if side[t] == 'GDI'][:FRONT_SIZE // 2] + [t for t in border if side[t] == 'Nod'][:FRONT_SIZE - FRONT_SIZE // 2]
    return side, front, proj


def profile_of(table, t):
    if t in table['capitals']:
        return CAPITAL_PROFILE
    for pn, members in table['profiles'].items():
        if t in members:
            return pn
    return DEFAULT_PROFILE


def reticles_of(table, shapes):
    out = []
    for t, g in enumerate(shapes):
        r = table['territories'][t]['keys'].get('reticle') if t < len(table['territories']) else None
        out.append((float(r[0]), float(r[1])) if r else representative(g))
    return out


def tour_names(token, tables=None):
    """Every name of the tour outside this theatre's table: {name: where}."""
    out = {}
    for (tok, i), nm in original_names().items():
        out[nm] = '%s %d' % (tok, i)
    for tok, tb in other_tables(token, tables).items():
        for i, ter in enumerate(tb['territories']):
            out.setdefault(ter['name'], '%s %d' % (tok, i))
    return out
