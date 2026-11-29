"""look.py SCALE TH NAME[:occ[:d]] ... : facade crops of composites side by side at SCALE (for review)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
from compose import *
scale, th = int(sys.argv[1]), sys.argv[2]
types = {b['name']: b for b in garrisonables()}
tiles = []
for i, a in enumerate(sys.argv[3:]):
    p = a.split(':')
    b = types[p[0]]
    occ = int(p[1]) if len(p) > 1 else b['maxocc']
    dmg = len(p) > 2
    hn, rgb = HOUSES[i % 4]
    cv, ns = tile(b, th, occ, dmg, rgb)
    W, H, fr = art(b, th)
    f = fr[0]
    # locate the draw point inside the tile again (same maths as compose.tile)
    left = min(-W // 2 + f['x'], -(b['fh'] + 1) * 24 - 24) - 4
    fb = flag_base(W, H, f, b['fw'], b['fh'])
    top = min(-H // 2 + f['y'], fb[1] - 40) - 4
    P = (-left, -top + 9)
    lay = slots.layout(b['name'], b['fw'], b['fh'], b['maxocc'])
    xs = [s[1] for s in lay] or [0]
    ys = [s[2] for s in lay] or [0]
    x0, x1 = P[0] + min(xs) - 22, P[0] + max(xs) + 22
    y0, y1 = P[1] + min(ys) - 34, P[1] + max(ys) + 14
    c = Canvas(x1 - x0, y1 - y0 + 9)
    for y in range(y0, y1):
        for x in range(x0, x1):
            if 0 <= x < cv.w and 0 <= y < cv.h:
                c.put(x - x0, y - y0 + 9, cv.px[y][x])
    label(c, '%s %d/%d S%d%s' % (b['name'], occ, b['maxocc'], ns, ' D' if dmg else ''))
    tiles.append(c)
cols = int(os.environ.get('COLS', '4'))
s = sheet(tiles, min(cols, len(tiles)))
s.save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr\\look.png'), scale)
print(s.w * scale, s.h * scale)
