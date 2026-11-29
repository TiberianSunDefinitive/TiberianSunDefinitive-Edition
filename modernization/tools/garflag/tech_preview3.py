"""tech_preview3.py: offline mock of the restored original flag (GARFLAG.SHP 22x37, 14 frames, pole base (1,36),
7-frame intact loop + 7-frame tattered loop) on tech structures and garrisoned buildings. Anchor maths
mirrors Garrison_Flag_Base / Draw_Garrison_Flag in building.cpp (same as tech_preview.py / preview.py).
Writes to modernization/assets/tech_flags/v3/:
  contact_neutral_{1x,2x}.png   neutral (LightGrey 0,0,220) flag, intact art+flag and damaged art+tattered flag
  contact_captured_{1x,2x}.png  captured: red house intact, blue house tattered
  garrison_example_2x.png       garrisoned civilian buildings (red intact / blue tattered)"""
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
from tslib import read_shp, load_pal, png

FLAG = r'C:\Westwood\SUN\GARFLAG.SHP'
POLE_X, POLE_Y, INSET, BAND, LOOP = 1, 36, 2, 3, 7
RAW = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\techflag\\raw\\\\')
RAW12 = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\\\')
OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\tech_flags\\v3\\\\')
os.makedirs(OUT, exist_ok=True)
P = {k: load_pal(RAW + k + '.PAL') for k in ('ISOTEM', 'ISOSNO', 'UNITTEM', 'UNITSNO')}

def remapped(pal, hue, sat=0.85, vmax=1.0):
    p = list(pal)
    for i in range(16, 32):
        r, g, b = pal[i]
        v = max(r, g, b) / 255.0 * vmax
        rr, gg, bb = colorsys.hsv_to_rgb(hue, sat, v)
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

FW, FH, flag = read_shp(FLAG)
assert (FW, FH, len(flag)) == (22, 37, 14), (FW, FH, len(flag))
BG = {'tem': (58, 66, 50), 'sno': (150, 156, 166)}

# (label, file, raw dir, foundation W, H, body palette, flag palette, theatre)
TECH = [
    ('CAHOSP', 'CTHOSP.SHP', RAW, 3, 4, 'UNITTEM', 'UNITTEM', 'tem'),
    ('CAHOSP', 'CAHOSP.SHP', RAW, 3, 4, 'UNITSNO', 'UNITSNO', 'sno'),
    ('ABAN16', 'ABAN16.SHP', RAW, 2, 2, 'ISOTEM', 'UNITTEM', 'tem'),
    ('ABAN16', 'ABAN16.SHP', RAW, 2, 2, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CITY19', 'CITY19.SHP', RAW, 2, 2, 'ISOTEM', 'UNITTEM', 'tem'),
    ('CITY19', 'CITY19.SHP', RAW, 2, 2, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CA0008', 'CT0008.SHP', RAW, 2, 3, 'ISOTEM', 'UNITTEM', 'tem'),
    ('CA0008', 'CA0008.SHP', RAW, 2, 3, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CA0009', 'CT0009.SHP', RAW, 2, 3, 'ISOTEM', 'UNITTEM', 'tem'),
    ('CA0009', 'CA0009.SHP', RAW, 2, 3, 'ISOSNO', 'UNITSNO', 'sno'),
    ('CAARAY', 'CTARAY.SHP', RAW, 2, 2, 'UNITTEM', 'UNITTEM', 'tem'),
]
if os.path.exists(RAW + 'CAARAY.SHP'):
    TECH.append(('CAARAY', 'CAARAY.SHP', RAW, 2, 2, 'UNITSNO', 'UNITSNO', 'sno'))

GARRISON = [('CITY05.SHP', 3, 2), ('CITY01.SHP', 4, 2), ('CT0001.SHP', 3, 3), ('CITY12.SHP', 2, 2)]

def tile(path, fw, fh, bpal, fpal, th, damaged, wave):
    W, H, fr = read_shp(path)
    n = len(fr)
    shapenum = 1 if damaged else 0
    frame = shapenum if shapenum < n // 2 else n // 2
    tattered = damaged and shapenum < n // 2
    pad = 48
    cw, ch = W + 2 * pad, H + 2 * pad
    cv = [[BG[th]] * cw for _ in range(ch)]
    cx, cy = pad + W // 2, pad + H // 2
    def put(x, y, c):
        if 0 <= x < cw and 0 <= y < ch: cv[y][x] = c
    f = fr[frame]
    for yy in range(f['h']):
        for xx in range(f['w']):
            v = f['pix'][yy * f['w'] + xx]
            if v: put(cx - W // 2 + f['x'] + xx, cy - H // 2 + f['y'] + yy, bpal[v])
    bx, by = base(W, H, f, fw, fh)
    bx += cx; by += cy
    ff = flag[(LOOP if tattered else 0) + wave % LOOP]
    ax, ay = bx + FW // 2 - POLE_X, by + FH // 2 - POLE_Y
    for yy in range(ff['h']):
        for xx in range(ff['w']):
            v = ff['pix'][yy * ff['w'] + xx]
            if v: put(ax - FW // 2 + ff['x'] + xx, ay - FH // 2 + ff['y'] + yy, fpal[v])
    print(os.path.basename(path), th, 'damaged' if damaged else 'intact', 'tattered', tattered, 'base rel', (bx - cx, by - cy))
    return cv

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

def neutral(p): return remapped(p, 0.0, 0.0, 220 / 255.0)   # LightGrey=0,0,220 (MP neutral scheme)
def red(p): return remapped(p, 0.0)
def blue(p): return remapped(p, 0.6)

for kind, intact_pal, tatter_pal in (('neutral', neutral, neutral), ('captured', red, blue)):
    tiles = []
    for i, (label, name, d, fw, fh, bpal, fpal, th) in enumerate(TECH):
        for damaged in (False, True):
            fp = (tatter_pal if damaged else intact_pal)(P[fpal])
            tiles.append(tile(d + name, fw, fh, P[bpal], fp, th, damaged, i * 3 + damaged))
    sheet(tiles, 1, 4, OUT + 'contact_%s_1x.png' % kind)
    sheet(tiles, 2, 4, OUT + 'contact_%s_2x.png' % kind)

iso = load_pal(RAW12 + 'ISOTEM.PAL')
unit = load_pal(RAW12 + 'UNITTEM.PAL')
tiles = []
for i, (name, fw, fh) in enumerate(GARRISON):
    for damaged in (False, True):
        tiles.append(tile(RAW12 + name, fw, fh, iso, (blue if damaged else red)(unit), 'tem', damaged, i * 3 + damaged))
sheet(tiles, 2, 4, OUT + 'garrison_example_2x.png')
