"""greenflash.py IN OUT : recolour warm (flame) palette indices in FireUp/FireProne flash frames to chem green."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, collections
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp, write_shp, load_pal
pal = load_pal((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\UNITTEM.PAL'))
W, H, fr = read_shp(sys.argv[1])
flash = [b + f * 6 + k for b in (164, 212) for f in range(8) for k in (0, 2, 4)]
calm = [b + f * 6 + k for b in (164, 212) for f in range(8) for k in (1, 3, 5)]
cf = collections.Counter(); cc = collections.Counter()
for i in flash: cf.update(v for v in fr[i]['pix'] if v)
for i in calm: cc.update(v for v in fr[i]['pix'] if v)
def warm(v):
    r, g, b = pal[v]; return r > 150 and r >= g and b < 0.6 * r and (r - b) > 80
# flame indices: warm colours that are (much) more common in flash frames
flame = sorted(v for v in cf if warm(v) and cf[v] > 3 * cc.get(v, 0))
lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]
greens = [v for v in range(1, 256) if pal[v][1] > 60 and pal[v][1] > 1.4 * pal[v][0] and pal[v][1] > 1.4 * pal[v][2] and not 16 <= v < 32]
def best(v):
    t = lum(pal[v]) * 0.95
    return min(greens, key=lambda g: abs(lum(pal[g]) - t) + 0.2 * abs(pal[g][0] - 0))
mp = {v: best(v) for v in flame}
print('flame idx', [(v, pal[v], cf[v], cc.get(v, 0)) for v in flame])
print('map', [(v, g, pal[g]) for v, g in mp.items()])
n = 0
for i in flash:
    p = fr[i]['pix']
    for k, v in enumerate(p):
        if v in mp: p[k] = mp[v]; n += 1
write_shp(sys.argv[2], W, H, fr)
print('recoloured px', n)
