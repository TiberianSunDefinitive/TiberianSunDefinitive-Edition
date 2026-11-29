"""allframes.py SHP OUT first count [cols] [scale] : labelled grid of frames (body + its shadow)."""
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
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sheet import Canvas, read_shp, load_pal, red_remap
pal = load_pal((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\UNITTEM.PAL'))
W, H, fr = read_shp(sys.argv[1]); half = len(fr) // 2
a = int(sys.argv[3]); n = int(sys.argv[4]); cols = int(sys.argv[5]) if len(sys.argv) > 5 else 16
sc = int(sys.argv[6]) if len(sys.argv) > 6 else 2
cw, ch = W * sc + 4, H * sc + 12
rows = (n + cols - 1) // cols
c = Canvas(cols * cw, rows * ch, (90, 110, 80))
rm = red_remap(pal)
for k in range(n):
    i = a + k; x = (k % cols) * cw; y = (k // cols) * ch
    c.text(x + 2, y + 2, str(i), (255, 255, 0))
    # cross at canvas centre (= object coord)
    for d in range(-2, 3): c.put(x + (W // 2) * sc + d, y + 10 + (H // 2) * sc, (0, 0, 0)); c.put(x + (W // 2) * sc, y + 10 + (H // 2) * sc + d, (0, 0, 0))
    sh = fr[i + half] if (half and i < half and len(fr) % 2 == 0) else None
    c.shp(x, y + 10, fr[i], pal, W, H, rm, sh, sc)
c.save(sys.argv[2]); print('saved', sys.argv[2], c.w, c.h)
