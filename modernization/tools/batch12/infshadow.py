"""infshadow.py [SHP]: per-frame feet point of the body and extents of the authored shadow for an
infantry SHP (default E1.SHP), relative to the canvas centre (the SHAPE_CENTER draw point). Used to
pick the infantry shadow pivot in code/shadowcast.cpp (modernization/docs/shadows.md)."""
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
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp
RAW = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'raw')

def pts(W, H, f):
    out = []
    for r in range(f['h']):
        for c in range(f['w']):
            if f['pix'][r * f['w'] + c]:
                out.append((f['x'] + c - W // 2, f['y'] + r - H // 2))
    return out

name = sys.argv[1] if len(sys.argv) > 1 else 'E1.SHP'
W, H, fr = read_shp(os.path.join(RAW, name))
half = len(fr) // 2
print(name, 'canvas', W, H, 'frames', len(fr))
for i in list(range(0, min(half, 8))) + list(range(8, half, max(1, half // 12))):
    b = pts(W, H, fr[i]); s = pts(W, H, fr[i + half])
    if not b or not s:
        continue
    fy = max(y for _, y in b)
    feet = [x for x, y in b if y >= fy - 1]
    fx = sum(feet) / len(feet)
    sx = sum(x for x, _ in s) / len(s); sy = sum(y for _, y in s) / len(s)
    print('%3d body y[%d..%d] feet=(%.1f,%d) | shadow n=%3d c=(%.1f,%.1f) x[%d..%d] y[%d..%d]' % (
        i, min(y for _, y in b), fy, fx, fy, len(s), sx, sy,
        min(x for x, _ in s), max(x for x, _ in s), min(y for _, y in s), max(y for _, y in s)))
