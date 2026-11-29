import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sheet import Canvas, read_shp, load_pal, red_remap
pal = load_pal((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\UNITTEM.PAL')); rm = red_remap(pal)
A = read_shp(sys.argv[1]); B = read_shp(sys.argv[2]); W, H = A[0], A[1]
idx = [164 + f * 6 for f in range(8)] + [212 + f * 6 for f in range(8)]
sc = 3; c = Canvas(len(idx) * W * sc, 2 * H * sc + 20, (90, 110, 80))
c.text(2, 2, 'BEFORE (TOP) / AFTER (BOTTOM)', (255, 255, 0), 2)
for k, i in enumerate(idx):
    for r, S in enumerate((A, B)):
        c.shp(k * W * sc, 20 + r * H * sc, S[2][i], pal, W, H, rm, S[2][i + 292], sc)
c.save(sys.argv[3]); print('ok')
