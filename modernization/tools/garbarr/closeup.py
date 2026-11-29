"""closeup.py: design_closeup.png - every GARBARR.SHP frame at 8x in four house colours.
Columns: SW wall / SE wall / face-on wall, each empty, manned, empty damaged, manned damaged.
Two blocks: slot variant 1 and 2 (alternate slots use alternate variants)."""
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

OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\garrison_barricades\\design_closeup.png')
W, H, fr = read_shp(G + 'GARBARR.SHP')
unit = load_pal(RAW + 'UNITTEM.PAL')
S = 8
CELL = W + 4
FACES = ['SW WALL', 'SE WALL', 'FACE-ON WALL']
STATES = ['EMPTY', 'MANNED', 'EMPTY DMG', 'MANNED DMG']
BLOCK_H = 22 + 4 * (H + 4)
cv = Canvas(18 + 12 * CELL, 2 * BLOCK_H + 4, (24, 24, 28))
for vi in range(2):
    oy = vi * BLOCK_H
    text(cv, 1, oy + 1, 'V%d' % (vi + 1), (255, 255, 255))
    for face in range(3):
        text(cv, 18 + face * 4 * CELL + 2, oy + 1, FACES[face], (255, 220, 120))
        for k in range(4):
            col = face * 4 + k
            words = STATES[k].split(' ')
            for li, wd in enumerate(words):
                text(cv, 18 + col * CELL + 1, oy + 8 + li * 6, wd, (180, 180, 190))
    for hi, (hn, rgb) in enumerate(HOUSES):
        pal = remap_pal(unit, rgb)
        y = oy + 22 + hi * (H + 4)
        text(cv, 1, y + 9, hn[:4], rgb)
        for col in range(12):
            face = col // 4
            cx = 18 + col * CELL
            for xx in range(W):
                base = 16 if face == 2 else 16 + ((xx - 12) // 2 if face == 0 else (12 - xx) // 2)
                for yy in range(H):
                    cv.put(cx + xx, y + yy, (118, 112, 100) if yy <= base else (70, 74, 60))
            cv.blit(W, H, fr[vi * 12 + col], pal, cx + W // 2, y + H // 2)
cv.save(OUT, S)
print('wrote', OUT, cv.w * S, cv.h * S)
