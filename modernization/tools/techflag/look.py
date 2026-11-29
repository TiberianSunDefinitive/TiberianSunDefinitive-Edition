"""Quick look at raw building art + its active anim (frame 0 of each, overlaid) to spot built-in flags."""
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
from tslib import read_shp, load_pal, png
RAW = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'raw') + os.sep
pal = load_pal(RAW + 'UNITTEM.PAL')
iso = load_pal(RAW + 'ISOTEM.PAL')
items = [('CTHOSP', 'CTHOSP_A', pal), ('CTARMR', 'CTARMR_A', pal), ('CTARAY', 'CTARAY_A', pal),
         ('ABAN16', None, iso), ('CITY19', None, iso), ('CT0008', None, iso), ('CT0009', None, iso)]
SC = 2
tiles = []
for body, anim, p in items:
    W, H, fr = read_shp(RAW + body + '.SHP')
    print(body, W, H, 'frames', len(fr))
    cv = [[(60, 70, 60)] * W for _ in range(H)]
    def blit(f, P):
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v:
                    X, Y = f['x'] + xx, f['y'] + yy
                    if 0 <= X < W and 0 <= Y < H: cv[Y][X] = P[v]
    blit(fr[0], p)
    if anim:
        aW, aH, af = read_shp(RAW + anim + '.SHP')
        print('  anim', anim, aW, aH, len(af))
        blit(af[0], p)
    tiles.append(cv)
h = max(len(t) for t in tiles)
rows = []
for y in range(h):
    line = []
    for t in tiles:
        line += t[y] if y < len(t) else [(0, 0, 0)] * len(t[0])
        line += [(0, 0, 0)] * 4
    b = bytearray()
    for c in line: b += bytes(c) * SC
    for _ in range(SC): rows.append(b)
png(RAW + '..' + os.sep + 'look.png', len(rows[0]) // 3, len(rows), rows)
