"""zoom.py NAME... : buildings at 3x with the foundation outline (dotted cyan) for close inspection."""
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
names = sys.argv[1:]
pal = {'T': load_pal(RAW + 'ISOTEM.PAL'), 'A': load_pal(RAW + 'ISOSNO.PAL')}
types = {b['name']: b for b in garrisonables()}
tiles = []
for n in names:
    b = types[n]
    th = 'T' if theater_file(b['image'], 'T') else 'A'
    W, H, fr = read_shp(RAW + theater_file(b['image'], th))
    f = fr[0]
    cv = Canvas(f['w'] + 40, f['h'] + 40)
    cx, cy = W // 2 - f['x'] + 20, H // 2 - f['y'] + 20
    cv.blit(W, H, f, pal[th], cx, cy)
    fw, fh = b['fw'], b['fh']
    for t in range(0, 481, 4):
        for (ax, ay, bx, by) in ((0, 0, fw * 24, fw * 12), (fw * 24, fw * 12, (fw - fh) * 24, (fw + fh) * 12),
                                 ((fw - fh) * 24, (fw + fh) * 12, -fh * 24, fh * 12), (-fh * 24, fh * 12, 0, 0)):
            cv.put(cx + round(ax + (bx - ax) * t / 480), cy + round(ay + (by - ay) * t / 480), (0, 220, 240))
    text(cv, 1, 1, n)
    tiles.append(cv)
w = sum(t.w + 2 for t in tiles)
h = max(t.h for t in tiles)
s = Canvas(w, h, (0, 0, 0))
x = 0
for t in tiles:
    s.paste(t, x, 0)
    x += t.w + 2
s.save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr\\zoom.png'), 3)
