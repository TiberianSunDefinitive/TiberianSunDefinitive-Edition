"""render_frames.py PAL OUTPNG SHP first count [scale]"""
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
from tslib import read_shp, load_pal, frames_png
pal = load_pal(sys.argv[1])
W, H, fr = read_shp(sys.argv[3])
a = int(sys.argv[4]); n = int(sys.argv[5]); sc = int(sys.argv[6]) if len(sys.argv) > 6 else 3
print(W, H, len(fr))
for i in range(a, a + n):
    f = fr[i]; print(i, f['x'], f['y'], f['w'], f['h'])
frames_png(sys.argv[2], W, H, fr, pal, list(range(a, a + n)), scale=sc)
