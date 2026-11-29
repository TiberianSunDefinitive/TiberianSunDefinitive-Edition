"""survey.py: every garrisonable building in its native theater with its foundation outline."""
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

OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr\\survey.png')
pal = {'T': load_pal(RAW + 'ISOTEM.PAL'), 'A': load_pal(RAW + 'ISOSNO.PAL')}
tiles = []
for b in garrisonables():
    th = 'T' if theater_file(b['image'], 'T') else 'A'
    fn = theater_file(b['image'], th)
    W, H, fr = read_shp(RAW + fn)
    f = fr[0]
    print(b['name'], fn, b['fw'], 'x', b['fh'], 'occ', b['maxocc'], 'art', W, H, 'n', len(fr), 'rect', f['x'], f['y'], f['w'], f['h'])
    cw, ch = max(W, 150), H + 14
    cv = Canvas(cw, ch)
    cx, cy = cw // 2, H // 2 + 10
    fw, fh = b['fw'], b['fh']
    cv.blit(W, H, fr[len(fr) // 2], None, cx, cy, shadow=True)
    cv.blit(W, H, f, pal[th], cx, cy)
    for t in range(241):
        for (ax, ay, bx, by) in ((0, 0, fw * 24, fw * 12), (fw * 24, fw * 12, (fw - fh) * 24, (fw + fh) * 12),
                                 ((fw - fh) * 24, (fw + fh) * 12, -fh * 24, fh * 12), (-fh * 24, fh * 12, 0, 0)):
            x = cx + round(ax + (bx - ax) * t / 240)
            y = cy + round(ay + (by - ay) * t / 240)
            if 0 <= x < cw and 0 <= y < ch and t % 3 == 0:
                cv.put(x, y, (0, 220, 240))
    text(cv, 2, 2, '%s %dx%d %d' % (b['name'], fw, fh, b['maxocc']))
    tiles.append(cv)

per = 6
cw = max(t.w for t in tiles)
rows = [tiles[i:i + per] for i in range(0, len(tiles), per)]
total_h = sum(max(t.h for t in r) + 2 for r in rows)
sheet = Canvas(per * (cw + 2), total_h, (0, 0, 0))
y = 0
for r in rows:
    for k, t in enumerate(r):
        sheet.paste(t, k * (cw + 2), y)
    y += max(t.h for t in r) + 2
sheet.save(OUT, 1)
print('wrote', OUT, sheet.w, sheet.h)
