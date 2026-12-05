"""common.py: shared loading for the garrison barricade tools."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, collections, os
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp, write_shp, load_pal, png

RAW = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw') + '\\'
G = 'C:\\Westwood\\SUN\\'
GAME = G
# The project art and INI files left the game folder for archives; their editable source is game-src/<ARCHIVE>.
if not os.path.isfile(G + 'GARBARR.SHP'):
    G = _SUN_DEV.replace("/", "\\") + '\\game-src\\PCACHE\\'


def data_file(name):
    """A game data file as the engine finds it: loose in the game folder, else its game-src copy."""
    if os.path.isfile(GAME + name):
        return GAME + name
    for arch in ('SUNFIRST', 'EXPAND99', 'PCACHE'):
        p = _SUN_DEV.replace("/", "\\") + '\\game-src\\' + arch + '\\' + name
        if os.path.isfile(p):
            return p
    return GAME + name


def parse(path, d):
    sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip()
            d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1)
            d[sec][k.strip()] = v.strip()
    return d


def garrisonables():
    R = collections.OrderedDict()
    for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'):
        parse(data_file(f), R)
    A = collections.OrderedDict()
    parse(data_file('art.ini'), A)
    out = []
    for sec, kv in R.items():
        if kv.get('CanBeOccupied', '').lower() in ('yes', 'true', '1'):
            img = kv.get('Image', sec)
            art = A.get(img, {})
            fw, fh = [int(x) for x in art.get('Foundation', '1x1').lower().split('x')]
            out.append(dict(name=sec, image=img, fw=fw, fh=fh, maxocc=int(kv.get('MaxNumberOccupants', '5') or 5),
                            height=float(art.get('Height', '0') or 0)))
    return out


def theater_file(image, theater):
    """theater: 'T' temperate or 'A' snow. Returns file name or None when the type has no art there."""
    if image.startswith('CITY'):
        return image + '.SHP' if theater == 'T' else None
    if image.startswith('ABAN'):
        return image + '.SHP' if theater == 'A' else None
    if image.startswith('CA') or image.startswith('CT'):
        n = 'C' + theater + image[2:] + '.SHP'
        return n if os.path.exists(RAW + n) else None
    return image + '.SHP' if os.path.exists(RAW + image + '.SHP') else None


def remap_pal(pal, rgb):
    """Remap ramp 16-31 to the house colour, keeping each entry's brightness (like the scheme converters)."""
    p = list(pal)
    ref = max(max(pal[i]) for i in range(16, 32)) or 1
    for i in range(16, 32):
        v = max(pal[i]) / ref
        p[i] = tuple(min(255, int(c * v)) for c in rgb)
    return p


HOUSES = [('GDI', (232, 176, 40)), ('NOD', (220, 32, 24)), ('BLUE', (48, 104, 240)), ('GREEN', (64, 192, 64))]
BG = (40, 40, 48)


class Canvas:
    def __init__(self, w, h, bg=BG):
        self.w, self.h = w, h
        self.px = [[bg] * w for _ in range(h)]

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def blit(self, W, H, f, pal, cx, cy, shadow=False):
        """SHP frame centred at (cx,cy) like SHAPE_CENTER; shadow = 50% darken."""
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v:
                    x = cx - W // 2 + f['x'] + xx
                    y = cy - H // 2 + f['y'] + yy
                    if not (0 <= x < self.w and 0 <= y < self.h):
                        continue
                    if shadow:
                        o = self.px[y][x]
                        self.px[y][x] = (o[0] // 2, o[1] // 2, o[2] // 2)
                    else:
                        self.px[y][x] = pal[v]

    def paste(self, other, ox, oy):
        for y in range(other.h):
            for x in range(other.w):
                self.put(ox + x, oy + y, other.px[y][x])

    def save(self, path, scale=1):
        rows = []
        for r in self.px:
            b = bytearray()
            for c in r:
                b += bytes(c) * scale
            for _ in range(scale):
                rows.append(bytes(b))
        png(path, self.w * scale, self.h * scale, rows)


FONT = {
    'A': '010101111101101', 'B': '110101110101110', 'C': '011100100100011', 'D': '110101101101110', 'E': '111100110100111',
    'F': '111100110100100', 'G': '011100101101011', 'H': '101101111101101', 'I': '111010010010111', 'J': '001001001101010',
    'K': '101101110101101', 'L': '100100100100111', 'M': '101111111101101', 'N': '110101101101101', 'O': '010101101101010',
    'P': '110101110100100', 'Q': '010101101110011', 'R': '110101110101101', 'S': '011100010001110', 'T': '111010010010010',
    'U': '101101101101111', 'V': '101101101101010', 'W': '101101111111101', 'X': '101101010101101', 'Y': '101101010010010',
    'Z': '111001010100111', '0': '111101101101111', '1': '010110010010111', '2': '110001010100111', '3': '110001010001110',
    '4': '101101111001001', '5': '111100110001110', '6': '011100111101111', '7': '111001010010010', '8': '111101111101111',
    '9': '111101111001110', '/': '001001010100100', '-': '000000111000000', ' ': '000000000000000', '.': '000000000000010',
    ':': '000010000010000', '(': '010100100100010', ')': '010001001001010', '+': '000010111010000', '=': '000111000111000',
}


def text(cv, x, y, s, c=(230, 230, 230)):
    for ch in s.upper():
        g = FONT.get(ch, FONT[' '])
        for i, bit in enumerate(g):
            if bit == '1':
                cv.put(x + i % 3, y + i // 3, c)
        x += 4
