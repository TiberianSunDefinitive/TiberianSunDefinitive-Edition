"""preview.py: offline mock of the garrison flag placement (mirrors Garrison_Flag_Base in building.cpp).
Each building: intact art + intact flag frame, damaged art + tattered flag frame. Cyan = foundation
diamond, yellow dot = pole base anchor."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, colorsys
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp, load_pal, png

RAW = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\\\')
OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\garrison_flag\\placement_preview.png')
FLAG = r'C:\Westwood\SUN\GARFLAG.SHP'
POLE_X, POLE_Y, INSET, BAND = 1, 36, 2, 3

BLD = [  # file, foundation W, H, label
    ('CITY05.SHP', 3, 2), ('CITY01.SHP', 4, 2), ('CT0001.SHP', 3, 3),
    ('CITY12.SHP', 2, 2), ('CT0003.SHP', 2, 2), ('CITY14.SHP', 1, 1),
]

iso = load_pal(RAW + 'ISOTEM.PAL')
unit = load_pal(RAW + 'UNITTEM.PAL')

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

def base(W, H, f, fw, fh):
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
SCALE = 2
tiles = []
for name, fw, fh in BLD:
    W, H, fr = read_shp(RAW + name)
    n = len(fr)
    for damaged in (False, True):
        shapenum = 1 if damaged else 0
        frame = shapenum if shapenum < n // 2 else n // 2
        tattered = damaged and shapenum < n // 2
        hue = 0.0 if not damaged else 0.6
        fpal = remapped(unit, hue)
        pad = 40
        cw, ch = W + 2 * pad, H + 2 * pad
        cv = [[(40, 40, 48)] * cw for _ in range(ch)]
        cx, cy = pad + W // 2, pad + H // 2   # draw point
        # foundation diamond, top vertex at draw point
        def put(x, y, c):
            if 0 <= x < cw and 0 <= y < ch: cv[y][x] = c
        for t in range(0, 241):
            for (ax, ay, bx, by) in (
                (0, 0, fw * 24, fw * 12), (fw * 24, fw * 12, (fw - fh) * 24, (fw + fh) * 12),
                ((fw - fh) * 24, (fw + fh) * 12, -fh * 24, fh * 12), (-fh * 24, fh * 12, 0, 0)):
                put(cx + round(ax + (bx - ax) * t / 240), cy + round(ay + (by - ay) * t / 240), (0, 200, 220))
        f = fr[frame]
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v: put(cx - W // 2 + f['x'] + xx, cy - H // 2 + f['y'] + yy, iso[v])
        bx, by = base(W, H, f, fw, fh)
        bx += cx; by += cy
        ff = flag[(0 if not tattered else 7) + 2]
        ax, ay = bx + FW // 2 - POLE_X, by + FH // 2 - POLE_Y
        for yy in range(ff['h']):
            for xx in range(ff['w']):
                v = ff['pix'][yy * ff['w'] + xx]
                if v: put(ax - FW // 2 + ff['x'] + xx, ay - FH // 2 + ff['y'] + yy, fpal[v])
        put(bx, by + 1, (255, 255, 0)); put(bx + 1, by + 1, (255, 255, 0))
        print(name, 'frames', n, 'drawn', frame, 'tattered', tattered, 'base rel', (bx - cx, by - cy))
        tiles.append(cv)

# lay out in rows of 4
rows_out = []
per = 4
for i in range(0, len(tiles), per):
    group = tiles[i:i + per]
    h = max(len(t) for t in group)
    for y in range(h):
        line = []
        for t in group:
            w = len(t[0])
            line += t[y] if y < len(t) else [(40, 40, 48)] * w
            line += [(0, 0, 0)] * 4
        rows_out.append(line)
    rows_out.append(None)
maxw = max(len(r) for r in rows_out if r)
img = []
for r in rows_out:
    r = r if r else [(0, 0, 0)] * maxw
    r = r + [(0, 0, 0)] * (maxw - len(r))
    b = bytearray()
    for c in r: b += bytes(c) * SCALE
    for _ in range(SCALE): img.append(b)
png(OUT, maxw * SCALE, len(img), img)
print('wrote', OUT, maxw * SCALE, len(img))
