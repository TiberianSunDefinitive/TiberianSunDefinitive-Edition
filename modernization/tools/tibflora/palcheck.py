import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr'))
from common import *
for n in ('ISOTEM.PAL', 'ISOSNO.PAL', 'UNITTEM.PAL', 'UNITSNO.PAL'):
    p = load_pal(RAW + n)
    gr = [(i, c) for i, c in enumerate(p) if c[1] > c[0] + 40 and c[1] > c[2] + 30]
    print(n, len(gr), gr[:40])
# which indices do tiberium overlays use
W, H, fr = read_shp(RAW + 'TIB01.TEM')
import collections
c = collections.Counter()
for f in fr[:len(fr)//2]:
    c.update(v for v in f['pix'] if v)
up = load_pal(RAW + 'UNITTEM.PAL')
print('TIB01 indices', sorted(c)[:80], len(c))
print([up[i] for i in sorted(c)][:60])
W, H, fr = read_shp(RAW + 'TREE01.TEM')
c = collections.Counter(v for v in fr[0]['pix'] if v)
print('TREE01 indices', sorted(c))
