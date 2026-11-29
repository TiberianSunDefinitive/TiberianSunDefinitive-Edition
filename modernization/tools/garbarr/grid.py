"""grid.py NAME... : lower part of each building at 4x with a pixel grid relative to the draw point
(minor line every 4 px, labelled line every 16 px), plus the current table segments in magenta."""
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
import slots

pal = {'T': load_pal(RAW + 'ISOTEM.PAL'), 'A': load_pal(RAW + 'ISOSNO.PAL')}
types = {b['name']: b for b in garrisonables()}
S = 4
panels = []
for n in sys.argv[1:]:
    b = types[n]
    th = 'T' if theater_file(b['image'], 'T') else 'A'
    W, H, fr = read_shp(RAW + theater_file(b['image'], th))
    f = fr[0]
    x0 = f['x'] - W // 2 - 4
    x1 = f['x'] + f['w'] - W // 2 + 4
    y1 = f['y'] + f['h'] - H // 2 + 4
    y0 = max(f['y'] - H // 2, y1 - 72)
    cv = Canvas(x1 - x0, y1 - y0)
    cv.blit(W, H, f, pal[th], -x0, -y0)
    segs = slots.type_segments(n, b['fw'], b['fh'])
    for s in segs:
        for t in range(s[3] + 1):
            x, y = slots.seg_point(s, t)
            cv.put(x - x0, y - y0, (255, 0, 255))
    big = Canvas(cv.w * S, cv.h * S + 10, (0, 0, 0))
    for y in range(cv.h):
        for x in range(cv.w):
            c = cv.px[y][x]
            gx, gy = x + x0, y + y0
            for dy in range(S):
                for dx in range(S):
                    cc = c
                    if (dx == 0 and gx % 4 == 0) or (dy == 0 and gy % 4 == 0):
                        cc = tuple(min(255, v + 40) for v in c)
                    if (dx == 0 and gx % 16 == 0) or (dy == 0 and gy % 16 == 0):
                        cc = (255, 255, 0)
                    big.put(x * S + dx, 10 + y * S + dy, cc)
    for gx in range(x0, x1):
        if gx % 16 == 0:
            text(big, (gx - x0) * S + 1, 2, str(gx), (255, 255, 0))
    for gy in range(y0, y1):
        if gy % 16 == 0:
            text(big, 1, 10 + (gy - y0) * S + 2, str(gy), (255, 255, 0))
    text(big, big.w - 40, 2, n, (0, 255, 255))
    panels.append(big)
w = max(p.w for p in panels)
h = sum(p.h + 4 for p in panels)
s = Canvas(w, h, (0, 0, 0))
y = 0
for p in panels:
    s.paste(p, 0, y)
    y += p.h + 4
s.save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr\\grid.png'), 1)
print(s.w, s.h)
