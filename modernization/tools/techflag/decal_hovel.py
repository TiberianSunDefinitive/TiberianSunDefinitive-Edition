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
from tslib import *
from PIL import Image

RAW = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\techflag\\raw')
OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\techflag\\out')
os.makedirs(OUT, exist_ok=True)
logo = Image.open(sys.argv[1]).convert('RGBA')
logo = logo.crop(logo.getbbox())
W8 = 8
l = logo.resize((W8, W8), Image.LANCZOS)
d = l.transform((W8, W8 + W8 // 2 + 1), Image.AFFINE, (1, 0, 0, 0.5, 1, -0.5 * W8), resample=Image.BILINEAR)
cand = [i for i in range(1, 256) if not (16 <= i <= 31)]
PLACE = {0: (62, 11), 1: (62, 8)}   # intact, damaged
for name, palname in (('CA0008', 'ISOSNO'), ('CT0008', 'ISOTEM')):
    pal = load_pal(os.path.join(RAW, palname + '.PAL'))
    def nearest(rgb):
        return min(cand, key=lambda i: sum((a - b) ** 2 for a, b in zip(pal[i], rgb)))
    W, H, fr = read_shp(os.path.join(RAW, name + '.SHP'))
    for fi, (DX, DY) in PLACE.items():
        f = fr[fi]; n = 0
        for y in range(d.height):
            for x in range(d.width):
                r, g, b, a = d.getpixel((x, y))
                if a < 128: continue
                px, py = DX + x, DY + y
                if 0 <= px < f['w'] and 0 <= py < f['h'] and f['pix'][py * f['w'] + px]:
                    f['pix'][py * f['w'] + px] = nearest((r, g, b)); n += 1
        print(name, 'frame', fi, 'pixels changed', n)
    write_shp(os.path.join(OUT, name + '.SHP'), W, H, fr)
    frames_png(os.path.join(OUT, name + '_check.png'), W, H, fr, pal, [0, 1], scale=5)
