"""seqsheet.py SHP OUT : E1Sequence state x 8 facings (first frame of each), with shadow."""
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
SEQ = [('READY', 0, 1, 1), ('WALK', 8, 6, 6), ('FIREUP', 164, 6, 6), ('FIREUP+1', 165, 6, 6), ('DOWN', 260, 2, 2), ('PRONE', 86, 1, 6),
       ('CRAWL', 86, 6, 6), ('FIREPRONE', 212, 6, 6), ('UP', 276, 2, 2), ('IDLE1 W', 56, 15, 0), ('IDLE2 E', 71, 14, 0), ('DIE1', 134, 15, 0), ('DIE2', 149, 15, 0)]
sc = 2; cw = W * sc; lab = 60
c = Canvas(lab + 8 * cw, len(SEQ) * H * sc, (90, 110, 80)); rm = red_remap(pal)
for r, (n, a, cnt, j) in enumerate(SEQ):
    c.text(2, r * H * sc + 4, n, (255, 255, 0))
    for f in range(8):
        i = a + f * j if j else a + f * (cnt // 8)
        c.text(lab + f * cw + 2, r * H * sc + 4, str(i), (200, 200, 200))
        c.shp(lab + f * cw, r * H * sc, fr[i], pal, W, H, rm, fr[i + half], sc)
c.save(sys.argv[2]); print('ok')
