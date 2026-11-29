"""dump.py FILE PAL first count scale : frames side by side on their full canvas, with index labels."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
from common import *
fn, paln, first, count, scale = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
W, H, fr = read_shp(RAW + fn if os.path.exists(RAW + fn) else fn)
pal = load_pal(RAW + paln)
print(fn, W, H, len(fr))
idx = list(range(first, min(first + count, len(fr))))
cv = Canvas((W + 2) * len(idx), H + 8, (255, 0, 255))
for k, i in enumerate(idx):
    f = fr[i]
    print(i, f['x'], f['y'], f['w'], f['h'])
    cv.blit(W, H, f, pal, k * (W + 2) + W // 2, 8 + H // 2)
    text(cv, k * (W + 2), 1, str(i), (0, 0, 0))
cv.save((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr\\dump.png'), scale)
