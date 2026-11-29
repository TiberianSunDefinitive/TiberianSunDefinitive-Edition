"""render.py PAL OUTPNG SHP... : render all frames of each SHP side-by-side (frames per row 16)."""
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
from tslib import read_shp, load_pal, png
pal = load_pal(sys.argv[1]); out = sys.argv[2]
rows_img = []
maxw = 0
blocks = []
for p in sys.argv[3:]:
    W, H, fr = read_shp(p)
    idx = list(range(len(fr)))[:32]
    blocks.append((W, H, fr, idx))
    print(os.path.basename(p), W, H, len(fr))
scale = 4
canvas_w = max(W * min(16, len(idx)) for W, H, fr, idx in blocks)
total_h = sum(H * ((len(idx) + 15) // 16) for W, H, fr, idx in blocks)
bg = (255, 0, 255)
cv = [[bg] * canvas_w for _ in range(total_h)]
oy = 0
for W, H, fr, idx in blocks:
    for k, i in enumerate(idx):
        f = fr[i]; bx = (k % 16) * W; by = oy + (k // 16) * H
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v:
                    X = bx + f['x'] + xx; Y = by + f['y'] + yy
                    if 0 <= X < canvas_w and 0 <= Y < total_h: cv[Y][X] = pal[v]
    oy += H * ((len(idx) + 15) // 16)
rows = []
for Y in range(total_h):
    r = bytearray()
    for X in range(canvas_w): r += bytes(cv[Y][X]) * scale
    for _ in range(scale): rows.append(r)
png(out, canvas_w * scale, total_h * scale, rows)
