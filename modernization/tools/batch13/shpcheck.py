import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, struct, collections
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp
def flags(path):
    d = open(path, 'rb').read()
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    c = collections.Counter()
    for i in range(n):
        x, y, w, h, fl = struct.unpack_from('<4HI', d, 8 + i*24)
        c[fl] += 1
    return c
R = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11\\raw\\')
G = 'C:\\Westwood\\SUN\\'
for a, b in (('FLAMEALL', 'CHEMFLAM'), ('TWLT026', 'CHEMSPLT'), ('SLAV', 'WEEDGUY')):
    print(a, dict(flags(R + a + '.SHP')), b, dict(flags(G + b + '.SHP')))
    W1, H1, f1 = read_shp(R + a + '.SHP'); W2, H2, f2 = read_shp(G + b + '.SHP')
    same_geom = all((p['x'], p['y'], p['w'], p['h']) == (q['x'], q['y'], q['w'], q['h']) for p, q in zip(f1, f2))
    same_mask = all(bytes(1 if v else 0 for v in p['pix']) == bytes(1 if v else 0 for v in q['pix']) for p, q in zip(f1, f2))
    print('  geom', same_geom, 'mask', same_mask, 'frames', len(f1), len(f2), 'opaque px', sum(sum(1 for v in q['pix'] if v) for q in f2))
    vals = collections.Counter(); [vals.update(v for v in q['pix'] if v) for q in f2]
    print('  top colours out', vals.most_common(8))
