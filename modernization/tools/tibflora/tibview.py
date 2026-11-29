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
import colorsys
up = load_pal(RAW + 'UNITTEM.PAL')


def neon(pal):
    p = list(pal)
    ref = max(pal[16])
    for i in range(16, 32):
        v = max(pal[i]) / ref
        r, g, b = colorsys.hsv_to_rgb(85 / 255, 1.0, v)
        p[i] = (int(r * 255), int(g * 255), int(b * 255))
    return p


P = neon(up)
tiles = []
for n in ('TIB01', 'TIB02', 'TIB05', 'TIB10'):
    W, H, fr = read_shp(RAW + n + '.TEM')
    print(n, W, H, len(fr), [(f['x'], f['y'], f['w'], f['h']) for f in fr[:12]])
    cv = Canvas(W * 12, H + 8)
    for k in range(min(12, len(fr) // 2)):
        cv.blit(W, H, fr[k], P, W * k + W // 2, H // 2 + 8)
        text(cv, W * k + 1, 1, str(k))
    text(cv, 20, 1, n)
    tiles.append(cv)
import compose
compose.sheet(tiles, 1).save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\tibflora\\tibview.png'), 3)
