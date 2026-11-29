import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
from flora import *
import compose_util as cu

rows = []
for th, names in (('T', ['TREE01', 'TREE08', 'TREE14', 'TREE22']), ('A', ['TREE02', 'TREE12', 'TREE19'])):
    for n in names:
        W, H, fr = read_shp(RAW + n + '.' + EXT[th])
        cv = Canvas(W * 4, H, (64, 76, 44) if th == 'T' else (176, 186, 200))
        draw(cv, W, H, fr, th, W // 2, H // 2, False)
        # unit-palette fidelity check: stage 0 re-matched to unit palette
        conv = [dict(f) for f in fr]
        conv[0] = dict(fr[0])
        conv[0]['pix'] = bytearray(nearest(th, ISO[th][v]) if v else 0 for v in fr[0]['pix'])
        draw(cv, W, H, conv, th, W + W // 2, H // 2, True)
        for st in (1, 2):
            W2, H2, f2 = mutate(n, th, st)
            draw(cv, W2, H2, f2, th, W * (1 + st) + W // 2, H // 2, True)
        text(cv, 2, 2, n + ' ' + th)
        rows.append(cv)
cu.sheet(rows, 1).save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\tibflora\\proto.png'), 3)
