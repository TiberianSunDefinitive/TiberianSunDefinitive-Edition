"""tech_preview.py: offline mock of the owner flag on player-held tech structures (Tech_Flag_Shown in
building.cpp; same anchor maths as Garrison_Flag_Base, mirrored from preview.py).
Each tile: intact art + intact flag frame (red house), damaged art + tattered flag frame (blue house).
Writes contact_1x.png and contact_2x.png to modernization/assets/tech_flags/."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, colorsys, os
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tslib import read_shp, load_pal, png

FLAG = r'C:\Westwood\SUN\GARFLAG.SHP'
POLE_X, POLE_Y, INSET, BAND = 1, 36, 2, 3

def remapped(pal, hue):
    p = list(pal)
    for i in range(16, 32):
        r, g, b = pal[i]
        v = max(r, g, b) / 255.0
        rr, gg, bb = colorsys.hsv_to_rgb(hue, 0.85, v)
        p[i] = (int(rr * 255), int(gg * 255), int(bb * 255))
    return p

def col_top(f, c):
    if c < 0 or c >= f['w']:
        return -1
    for row in range(f['h']):
        if f['pix'][row * f['w'] + c]:
            return row
    return -1

def base(W, H, f, fw, fh):   # mirrors Garrison_Flag_Base
    mid_x = (fw - fh) * 12
    half_w, half_h = W // 2, H // 2
    column = half_w + mid_x - f['x']
    top = -1
    for dx in range(-BAND, BAND + 1):
        r = col_top(f, column + dx)
        if r >= 0 and (top < 0 or r < top): top = r
    reach = BAND + 1
    while top < 0 and reach < f['w']:
        l = col_top(f, column - reach); r = col_top(f, column + reach)
        if l >= 0: top = l
        if r >= 0 and (top < 0 or r < top): top = r
        reach += 1
    if top < 0: top = 0
    y = min(top + INSET, max(f['h'] - 1, 0))
    return mid_x, f['y'] + y - half_h

RAW = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\techflag\\raw\\\\')
OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\tech_flags\\\\')
P = {k: load_pal(RAW + k + '.PAL') for k in ('ISOTEM', 'ISOSNO', 'UNITTEM', 'UNITSNO')}

# (type, file, foundation W, H, body palette, flag palette, theatre)
BLD = [
    ('CAHOSP Tech Hospital', 'CTHOSP.SHP', 3, 4, 'UNITTEM', 'UNITTEM', 'tem'),
    ('CAHOSP Tech Hospital', 'CAHOSP.SHP', 3, 4, 'UNITSNO', 'UNITSNO', 'sno'),
    ('ABAN16 Tech Mech Bay', 'ABAN16.SHP', 2, 2, 'ISOTEM', 'UNITTEM', 'tem'),
    ('ABAN16 Tech Mech Bay', 'ABAN16.SHP', 2, 2, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CITY19 Tech Mech Bay', 'CITY19.SHP', 2, 2, 'ISOTEM', 'UNITTEM', 'tem'),
    ('CITY19 Tech Mech Bay', 'CITY19.SHP', 2, 2, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CA0008 Mutant Hovel', 'CT0008.SHP', 2, 3, 'ISOTEM', 'UNITTEM', 'tem'),
    ('CA0008 Mutant Hovel', 'CA0008.SHP', 2, 3, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CA0009 Mutant Hovel', 'CT0009.SHP', 2, 3, 'ISOTEM', 'UNITTEM', 'tem'),
    ('CA0009 Mutant Hovel', 'CA0009.SHP', 2, 3, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CAARAY Civilian Array', 'CTARAY.SHP', 2, 2, 'UNITTEM', 'UNITTEM', 'tem'),
]

FW, FH, flag = read_shp(FLAG)
BG = {'tem': (58, 66, 50), 'sno': (150, 156, 166)}

def tile(name, fw, fh, bpal, fpalname, th, damaged, wave):
    W, H, fr = read_shp(RAW + name)
    n = len(fr)
    shapenum = 1 if damaged else 0
    frame = shapenum if shapenum < n // 2 else n // 2
    tattered = damaged and shapenum < n // 2
    fpal = remapped(P[fpalname], 0.0 if not damaged else 0.6)
    pad = 36
    cw, ch = W + 2 * pad, H + 2 * pad
    cv = [[BG[th]] * cw for _ in range(ch)]
    cx, cy = pad + W // 2, pad + H // 2
    def put(x, y, c):
        if 0 <= x < cw and 0 <= y < ch: cv[y][x] = c
    f = fr[frame]
    for yy in range(f['h']):
        for xx in range(f['w']):
            v = f['pix'][yy * f['w'] + xx]
            if v: put(cx - W // 2 + f['x'] + xx, cy - H // 2 + f['y'] + yy, P[bpal][v])
    bx, by = base(W, H, f, fw, fh)
    bx += cx; by += cy
    ff = flag[(7 if tattered else 0) + wave]
    ax, ay = bx + FW // 2 - POLE_X, by + FH // 2 - POLE_Y
    for yy in range(ff['h']):
        for xx in range(ff['w']):
            v = ff['pix'][yy * ff['w'] + xx]
            if v: put(ax - FW // 2 + ff['x'] + xx, ay - FH // 2 + ff['y'] + yy, fpal[v])
    print(name, th, 'damaged' if damaged else 'intact', 'frames', n, 'base rel', (bx - cx, by - cy))
    return cv

tiles = []
for i, (label, name, fw, fh, bpal, fpal, th) in enumerate(BLD):
    for damaged in (False, True):
        tiles.append(tile(name, fw, fh, bpal, fpal, th, damaged, (i * 3 + damaged) % 7))

def sheet(tiles, scale, per, path):
    rows_out = []
    for i in range(0, len(tiles), per):
        group = tiles[i:i + per]
        h = max(len(t) for t in group)
        for y in range(h):
            line = []
            for t in group:
                line += t[y] if y < len(t) else [(0, 0, 0)] * len(t[0])
                line += [(0, 0, 0)] * 3
            rows_out.append(line)
        rows_out += [None] * 3
    maxw = max(len(r) for r in rows_out if r)
    img = []
    for r in rows_out:
        r = r if r else [(0, 0, 0)] * maxw
        r = r + [(0, 0, 0)] * (maxw - len(r))
        b = bytearray()
        for c in r: b += bytes(c) * scale
        for _ in range(scale): img.append(b)
    png(path, maxw * scale, len(img), img)
    print('wrote', path, maxw * scale, len(img))

sheet(tiles, 1, 4, OUT + 'contact_1x.png')
sheet(tiles, 2, 4, OUT + 'contact_2x.png')
