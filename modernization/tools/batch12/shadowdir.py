"""shadowdir.py SHP... : measures where the authored shadow frames fall relative to the body.
Prints, for frame 0 and its shadow frame (n/2), the opaque-pixel centroid and extents in canvas
pixels relative to the canvas centre (the engine's SHAPE_CENTER point). Used to derive the
baked-in sun direction that code/shadowcast.cpp re-projects."""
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

def stats(W, H, f):
    xs = ys = n = 0; minx = miny = 1 << 30; maxx = maxy = -(1 << 30)
    for r in range(f['h']):
        for c in range(f['w']):
            if f['pix'][r * f['w'] + c]:
                x = f['x'] + c - W // 2; y = f['y'] + r - H // 2
                xs += x; ys += y; n += 1
                minx = min(minx, x); maxx = max(maxx, x); miny = min(miny, y); maxy = max(maxy, y)
    if n == 0:
        return 'empty'
    return 'n=%5d centroid=(%6.1f,%6.1f) x[%d..%d] y[%d..%d]' % (n, xs / n, ys / n, minx, maxx, miny, maxy)

for name in sys.argv[1:]:
    W, H, fr = read_shp(os.path.join(RAW, name))
    half = len(fr) // 2
    print(name, 'canvas', W, H, 'frames', len(fr))
    for i in (0,):
        print('  body  ', i, stats(W, H, fr[i]))
        print('  shadow', i + half, stats(W, H, fr[i + half]))
