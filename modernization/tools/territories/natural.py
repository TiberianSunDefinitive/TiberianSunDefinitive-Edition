"""Natural Earth 1:10m loaders for the territory tools (land mask, provinces)."""
import os, pickle
from tcommon import *
import shapefile
from shapely.geometry import shape as to_geometry, Polygon, MultiPolygon, box
from shapely.ops import unary_union
from shapely.strtree import STRtree
from shapely import make_valid

NE = os.environ.get('NE_DIR') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'naturalearth10m')
CACHE = os.path.join(NE, 'territories_cache.pkl')
BASE = 'https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/'
FILES = {
    'ne_10m_land': '10m_physical/',
    'ne_10m_lakes': '10m_physical/',
    'ne_10m_admin_0_countries': '10m_cultural/',
    'ne_10m_admin_1_states_provinces': '10m_cultural/',
}


def fetch():
    import urllib.request
    os.makedirs(NE, exist_ok=True)
    for name, sub in FILES.items():
        for ext in ('shp', 'shx', 'dbf'):
            path = os.path.join(NE, name + '.' + ext)
            if not os.path.exists(path):
                print('fetching', name + '.' + ext, flush=True)
                urllib.request.urlretrieve(BASE + sub + name + '.' + ext, path)


def _poly(geom):
    g = to_geometry(geom)
    if not g.is_valid:
        g = make_valid(g)
    return g


def load():
    if os.path.exists(CACHE):
        return pickle.load(open(CACHE, 'rb'))
    fetch()
    rd =lambda n: shapefile.Reader(os.path.join(NE, n))
    land = unary_union([_poly(s.__geo_interface__) for s in rd('ne_10m_land').shapes()])
    lr = rd('ne_10m_lakes')
    fields = [f[0] for f in lr.fields[1:]]
    rank = fields.index('scalerank')
    lakes = [_poly(s.__geo_interface__) for s, rec in zip(lr.shapes(), lr.records()) if rec[rank] <= 7]
    land = land.difference(unary_union(lakes).buffer(0))
    a1 = rd('ne_10m_admin_1_states_provinces')
    atoms = []
    have = set()
    for s, rec in zip(a1.shapes(), a1.records()):
        r = rec.as_dict()
        g = _poly(s.__geo_interface__)
        if g.is_empty:
            continue
        atoms.append(dict(name=r['name'], adm0=r['adm0_a3'], adm0name=r.get('admin', ''), geom=g, code=r.get('adm1_code', '')))
        have.add(r['adm0_a3'])
    a0 = rd('ne_10m_admin_0_countries')
    for s, rec in zip(a0.shapes(), a0.records()):
        r = rec.as_dict()
        if r['ADM0_A3'] in have:
            continue
        g = _poly(s.__geo_interface__)
        if g.is_empty:
            continue
        atoms.append(dict(name=r['NAME'], adm0=r['ADM0_A3'], adm0name=r['ADMIN'], geom=g, code=r['ADM0_A3']))
    data = dict(land=land, atoms=atoms)
    pickle.dump(data, open(CACHE, 'wb'))
    return data

if __name__ == '__main__':
    d = load()
    print(len(d['atoms']), d['land'].geom_type)
