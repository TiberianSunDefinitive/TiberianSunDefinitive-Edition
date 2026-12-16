"""Draws whole crossings out of the built pieces, offline:  py -I narrow_high_view.py ART OUT.png TEM|SNO [scale]
Rows: two lanes and truss, whole; columns: east-west, north-south; then the same with a damaged first span and the middle span gone."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import highbridge_ref as H
from PIL import Image
from tslib import read_shp
T = H.T; art, dst, ext = sys.argv[1:4]; K = int(sys.argv[4]) if len(sys.argv) > 4 else 1; pal = T.palette(ext); shp = {k: read_shp(open(os.path.join(art, k+'.'+ext), 'rb').read()) for k in ('NHBRDG', 'THBRDG')}
def first(n): return sum(m+2 for m in range(2, n))
def view(kind, ew, broken):
    W, HH = 620, 400; im = Image.new('RGB', (W, HH), (96, 84, 60) if ext == 'TEM' else (190, 205, 220)); px = im.load(); zb = {}; sg = 1 if ew else -1; R = {'two': 4, 'truss': 3}[kind]; dr = 2 if kind == 'two' else 1; ox, oy = (110, 120) if ew else (W-110, 120)
    at = (lambda l, r: (l, r)) if ew else (lambda l, r: (r, l))
    def put(x, y, v, d):
        if v and 0 <= x < W and 0 <= y < HH and d <= zb.get((x, y), 1e9): px[x, y] = pal[v]; zb[(x, y)] = d
    def tile(k, l):
        m = T.Tmp(open(os.path.join(art, 'NHRD%02d.%s' % (k+1+(12 if kind == 'truss' else 0), ext)), 'rb').read()); tx, ty = at(l, 0)
        for i, c in enumerate(m.cells):
            if not c: continue
            x, y = tx+i % m.cx, ty+i//m.cx; X, gy = ox+24*(x-y)-24, oy+12*(x+y); Y = gy-12*(c['height']+(4 if k % 12 > 5 else 0)); n = 0; gy2 = gy
            for j, a, w in T.diamond_rows():
                for q in range(a, a+w): put(X+q, Y+j, c['pix'][n], c['z'][n]-gy2); n += 1
            if c['extra']:
                o = c['off']+c['extra_z_off']
                for p, v in enumerate(c['extra']): put(X+c['ex']-c['x']+p % c['ew'], Y+c['ey']-c['y']+p//c['ew'], v, m.data[o+p]-gy2)
    b = 0 if ew else 3; r = 6 if ew else 9
    tile(r+1, -(4 if ew else 4)); tile(b, 0); tile(b+2, 5); tile(b+2, 10); tile(b+1, 15); tile(r, 17); tile(r+2, 18)
    for s, (l0, n) in enumerate(((2, 3), (6, 4), (11, 4))):
        if broken and s == 1: continue
        for lay in (0, 1):
            for k in (range(n+2) if kind == 'truss' else range(1, n+1)):
                l = l0+k-1; x, y = at(l, dr); X, Y = ox+24*(x-y), oy+12*(x+y)+12-(13 if ew else 25)
                if kind == 'two':
                    if lay: continue
                    w, h, fr = shp['NHBRDG']; f = fr[(0 if ew else 9)+(([5, 6, 4][k-1]) if broken and s == 0 else k % 4)]
                else: w, h, fr = shp['THBRDG']; f = fr[(((0 if ew else 2)+(1 if broken and s == 0 else 0))*30+first(n)+k)*2+lay]
                for p, v in enumerate(f['pix']): put(X-w//2+f['x']+p % f['w'], Y-h//2+f['y']+p//f['w'], v, -9999)
    return im
im = [view(k, e, b) for b in (False, True) for k in ('two', 'truss') for e in (True, False)]
o = Image.new('RGB', (1240, 1600))
for i, m in enumerate(im): o.paste(m, (i % 2*620, i//2*400))
o.resize((1240*K, 1600*K), 0).save(dst)
