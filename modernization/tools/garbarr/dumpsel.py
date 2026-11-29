"""dumpsel.py OUT SCALE FILE:PAL:frame ... : selected frames, data rect only, with grid every 4 px."""
from common import *
out, scale = sys.argv[1], int(sys.argv[2])
items = []
for a in sys.argv[3:]:
    fn, pn, fi = a.split(':')
    W, H, fr = read_shp(RAW + fn)
    items.append((fr[int(fi)], load_pal(RAW + pn), a))
w = sum(f['w'] + 3 for f, p, a in items)
h = max(f['h'] for f, p, a in items)
cv = Canvas(w, h, (255, 0, 255))
x = 0
for f, p, a in items:
    print(a, 'rect', f['x'], f['y'], f['w'], f['h'])
    for yy in range(f['h']):
        for xx in range(f['w']):
            v = f['pix'][yy * f['w'] + xx]
            cv.put(x + xx, yy, p[v] if v else ((255, 0, 255) if (xx + yy) % 2 else (230, 0, 230)))
    x += f['w'] + 3
cv.save(out, scale)
