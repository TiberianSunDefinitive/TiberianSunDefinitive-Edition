"""remapview.py SHP OUT idx,idx,... : frames drawn 3 ways: palette / remap16-31 in cyan / indices 1-15 & 32-47 (FS remap range?) in magenta"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sheet import Canvas, read_shp, load_pal
pal = load_pal((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\UNITTEM.PAL'))
W, H, fr = read_shp(sys.argv[1])
idx = [int(v) for v in sys.argv[3].split(',')]
sc = 4
c = Canvas(len(idx) * W * sc, 3 * H * sc, (90, 110, 80))
for k, i in enumerate(idx):
    f = fr[i]
    c.shp(k * W * sc, 0, f, pal, W, H, None, None, sc)
    c.shp(k * W * sc, H * sc, f, pal, W, H, {v: (0, 255, 255) for v in range(16, 32)}, None, sc)
    reds = {v: (255, 0, 255) for v in range(256) if pal[v][0] > 120 and pal[v][1] < 80 and pal[v][2] < 80 and not 16 <= v < 32}
    c.shp(k * W * sc, 2 * H * sc, f, pal, W, H, reds, None, sc)
    c.text(k * W * sc + 2, 2, str(i), (255, 255, 0), 2)
c.save(sys.argv[2])
cnt = collections.Counter()
for f in fr[:len(fr) // 2]: cnt.update(v for v in f['pix'] if v)
print('non-remap reddish indices:', [(v, pal[v], cnt[v]) for v in sorted(cnt) if pal[v][0] > 120 and pal[v][1] < 90 and pal[v][2] < 90 and not 16 <= v < 32])
print('remap 16-31 counts:', [(v, cnt[v]) for v in range(16, 32)])
