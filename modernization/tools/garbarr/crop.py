"""crop.py IN.png x y w h OUT.png : crop an RGB PNG written by tslib.png (no filters other than 0)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, zlib, struct
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import png


def read_png(path):
    d = open(path, 'rb').read()
    p = 8
    idat = b''
    while p < len(d):
        n = struct.unpack('>I', d[p:p + 4])[0]
        t = d[p + 4:p + 8]
        if t == b'IHDR':
            w, h = struct.unpack('>II', d[p + 8:p + 16])
        elif t == b'IDAT':
            idat += d[p + 8:p + 8 + n]
        p += 12 + n
    raw = zlib.decompress(idat)
    rows = [raw[y * (w * 3 + 1) + 1:(y + 1) * (w * 3 + 1)] for y in range(h)]
    return w, h, rows


if __name__ == '__main__':
    src, x, y, w, h, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]), sys.argv[6]
    W, H, rows = read_png(src)
    png(out, w, h, [rows[yy][x * 3:(x + w) * 3] for yy in range(y, y + h)])
