"""survey.py: dump every tree/bush/FONA/TIBTRE frame (frame count, sizes) and a contact sheet."""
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

PAL = {'TEM': load_pal(RAW + 'ISOTEM.PAL'), 'SNO': load_pal(RAW + 'ISOSNO.PAL')}
names = ['TREE%02d' % i for i in range(1, 26)] + ['TIBTRE01', 'TIBTRE02', 'TIBTRE03'] + ['FONA%02d' % i for i in range(1, 16)]
tiles = []
for ext in ('TEM', 'SNO'):
    for n in names:
        fn = RAW + n + '.' + ext
        if not os.path.exists(fn):
            continue
        W, H, fr = read_shp(fn)
        print(n, ext, W, H, len(fr), [(f['x'], f['y'], f['w'], f['h']) for f in fr][:3])
        k = len(fr) // 2
        cv = Canvas(W * 2 + 4, H + 10)
        cv.blit(W, H, fr[k], None, W // 2, H // 2 + 10, shadow=True)
        cv.blit(W, H, fr[0], PAL[ext], W // 2, H // 2 + 10)
        if len(fr) > 2:
            cv.blit(W, H, fr[1], PAL[ext], W + 4 + W // 2, H // 2 + 10)
        text(cv, 1, 1, '%s %s %d' % (n, ext, len(fr)))
        tiles.append(cv)

import compose  # noqa  (sheet helper)
s = compose.sheet(tiles, 10)
s.save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\tibflora\\survey.png'), 2)
