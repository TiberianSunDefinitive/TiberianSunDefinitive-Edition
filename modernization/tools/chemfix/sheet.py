"""sheet helpers: grid render of SHP frames with tiny text labels (no PIL)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp, load_pal, png

FONT = {  # 3x5
 '0': '111101101101111', '1': '010110010010111', '2': '111001111100111', '3': '111001111001111', '4': '101101111001001',
 '5': '111100111001111', '6': '111100111101111', '7': '111001001001001', '8': '111101111101111', '9': '111101111001111',
 'A': '010101111101101', 'B': '110101110101110', 'C': '011100100100011', 'D': '110101101101110', 'E': '111100110100111',
 'F': '111100110100100', 'G': '011100101101011', 'H': '101101111101101', 'I': '111010010010111', 'J': '001001001101010',
 'K': '101101110101101', 'L': '100100100100111', 'M': '101111111101101', 'N': '110101101101101', 'O': '010101101101010',
 'P': '110101110100100', 'Q': '010101101110011', 'R': '110101110101101', 'S': '011100010001110', 'T': '111010010010010',
 'U': '101101101101111', 'V': '101101101101010', 'W': '101101111111101', 'X': '101101010101101', 'Y': '101101010010010',
 'Z': '111001010100111', ' ': '000000000000000', '-': '000000111000000', '/': '001001010100100', ':': '000010000010000',
 '.': '000000000000010', ',': '000000000010100', '=': '000111000111000', '+': '000010111010000', '(': '010100100100010',
 ')': '010001001001010', '#': '101111101111101', '>': '100010001010100'}

class Canvas:
    def __init__(s, w, h, bg=(40, 40, 48)):
        s.w, s.h = w, h; s.px = [[bg] * w for _ in range(h)]
    def put(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.h: s.px[y][x] = c
    def text(s, x, y, t, c=(255, 255, 255), sc=1):
        for ch in t.upper():
            g = FONT.get(ch, FONT[' '])
            for i in range(15):
                if g[i] == '1':
                    for a in range(sc):
                        for b in range(sc): s.put(x + (i % 3) * sc + a, y + (i // 3) * sc + b, c)
            x += 4 * sc
    def rect(s, x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w): s.put(xx, yy, c)
    def shp(s, x, y, f, pal, W, H, remap=None, shadow=None, sc=1, ox=0, oy=0):
        """draw frame f with its frame offset; shadow frame drawn first as dark tint."""
        if shadow is not None:
            for yy in range(shadow['h']):
                for xx in range(shadow['w']):
                    if shadow['pix'][yy * shadow['w'] + xx]:
                        X = x + (shadow['x'] + xx + ox) * sc; Y = y + (shadow['y'] + yy + oy) * sc
                        for a in range(sc):
                            for b in range(sc):
                                if 0 <= X + a < s.w and 0 <= Y + b < s.h:
                                    r, g, bb = s.px[Y + b][X + a]; s.px[Y + b][X + a] = (r // 2, g // 2, bb // 2)
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v:
                    if remap and v in remap: c = remap[v]
                    else: c = pal[v]
                    X = x + (f['x'] + xx + ox) * sc; Y = y + (f['y'] + yy + oy) * sc
                    for a in range(sc):
                        for b in range(sc): s.put(X + a, Y + b, c)
    def save(s, path):
        png(path, s.w, s.h, [b''.join(bytes(c) for c in row) for row in s.px])

def red_remap(pal):
    """approximate house remap: indices 16-31 -> red ramp (Nod)"""
    return {16 + i: (max(0, 255 - i * 14), max(0, 40 - i * 2), max(0, 40 - i * 2)) for i in range(16)}
