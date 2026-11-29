"""vview.py START COUNT [table]: buildings cropped at 2x with the fitted (or table) wall-base V in magenta."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
from common import *
from vfit import analyse
import slots

start, count = int(sys.argv[1]), int(sys.argv[2])
use_table = len(sys.argv) > 3
pal = {'T': load_pal(RAW + 'ISOTEM.PAL'), 'A': load_pal(RAW + 'ISOSNO.PAL')}
tiles = []
for b in garrisonables()[start:start + count]:
    th = 'T' if theater_file(b['image'], 'T') else 'A'
    W, H, fr = read_shp(RAW + theater_file(b['image'], th))
    f = fr[0]
    cv = Canvas(f['w'] + 30, f['h'] + 30)
    cx, cy = W // 2 - f['x'] + 15, H // 2 - f['y'] + 15
    cv.blit(W, H, f, pal[th], cx, cy)
    if use_table:
        bx, by, l, r = slots.layout(b)[:4]
    else:
        bx, by, l, r = analyse(b, th)
    for x in range(-l, r + 1):
        cv.put(cx + bx + x, cy + by - abs(x) // 2, (255, 0, 255))
    text(cv, 1, 1, '%s %d %d %d %d' % (b['name'], bx, by, l, r))
    tiles.append(cv)
w = sum(t.w + 2 for t in tiles)
h = max(t.h for t in tiles)
s = Canvas(w, h, (0, 0, 0))
x = 0
for t in tiles:
    s.paste(t, x, 0)
    x += t.w + 2
s.save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr\\vview.png'), 2)
print(s.w * 2, s.h * 2)
