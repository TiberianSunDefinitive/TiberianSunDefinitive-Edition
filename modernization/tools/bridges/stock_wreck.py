"""Heaps of broken deck under the stock elevated bridges, cut from the decks' own pictures.

  py -I stock_wreck.py OUT        writes HBWRCK (road) and RBWRCK (railway), .TEM and .SNO

Six frames each: (axis*3+variant), axis 0 east-west, 1 north-south; one deck cell long, the frame's middle is the cell's middle on the ground.
"""
import math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'latgen')); sys.path.insert(0, os.path.join(HERE, '..', 'halfcliff'))
import narrow_high_build as B
from tslib import read_shp, write_shp
T = B.T; Q = 4; FW, FH = 192, 140; THICK = 7.
def noise(t, seed): return .5*np.sin(t*4.7+seed)+.3*np.sin(t*11.3+seed*2.1)+.2*np.sin(t*23.+seed*3.7)
def deck(name, ext, ew):
    """Colour and cover of one whole deck cell, and the ends of its road plane across."""
    W, H, fr = read_shp(T.read(name+'.'+ext)); a = B.whole(fr[0 if ew else 9], W, H); pal = np.array(T.palette(ext)).astype(np.float32); sg = 1 if ew else -1; cy = H//2-(35 if ew else 23)
    ys, xs = np.where(a); c = (ys+.5-cy)/12-sg*(xs+.5-W/2)/24; return a, pal, W, H, sg, cy, float(c.min()), float(c.max())
def heap(name, ext, ew, variant):
    a, pal, W, H, sg, cy, w0, w1 = deck(name, ext, ew); rnd = np.random.RandomState(31*variant+7*ew+(3 if name[0] == 'R' else 0)); near = 1.95      # past it the picture shows the side wall
    C, M = np.zeros((FH*Q, FW*Q, 3), np.float32), np.zeros((FH*Q, FW*Q), np.float32); Y, X = np.mgrid[0:FH*Q, 0:FW*Q]; gx = (X+.5)/Q-FW/2; gy = (Y+.5)/Q-FH/2
    cuts = [-2.2, -1.35+rnd.uniform(-.2, .2), -.35+rnd.uniform(-.25, .25), .75+rnd.uniform(-.25, .25), near]; slabs = []
    for i in range(4):
        mid = rnd.uniform(-.2, .2); both = [(-.60, mid), (mid, .60)] if rnd.rand() < .7 else [(-.60, .60)]
        for s0, s1 in both:
            if len(both) == 1 or rnd.rand() > .16: slabs.append((cuts[i], cuts[i+1], s0, s1))
    slabs.sort(key=lambda q: q[0]+q[1]+q[2]+q[3])
    for p0, p1, s0, s1 in slabs:
        ts, tw = rnd.uniform(-9, 9), rnd.uniform(-7, 7); ds, dw, th = rnd.uniform(-.16, .16), rnd.uniform(-.16, .16), rnd.uniform(-.26, .26); mw, ms = (p0+p1)/2, (s0+s1)/2
        hs, hw = (s1-s0)/2, (p1-p0)/2; lift = (abs(ts)*hs+abs(tw)*hw)*.75+rnd.uniform(-2, 3); sd = rnd.uniform(0, 9); co, si = math.cos(th), math.sin(th)
        cx, cy0 = sg*24*(ms-mw), 12*(ms+mw); r = 24*(hs+hw)+14; x0, x1 = [int(np.clip((v+FW/2)*Q, 0, FW*Q)) for v in (cx-r, cx+r)]; y0, y1 = [int(np.clip((v+FH/2)*Q, 0, FH*Q)) for v in (cy0-r*.6-16, cy0+r*.6+12)]
        wx, wy = gx[y0:y1, x0:x1], gy[y0:y1, x0:x1]; CC, MM = C[y0:y1, x0:x1], M[y0:y1, x0:x1]
        # on screen: x = sg*24*(s-w), y = 12*(s+w)-z with z = lift+ts*(s-ms)+tw*(w-mw); the cell's middle lies on the ground row gy = 0
        def at(z0):
            A = wx*sg/24; Bq = wy+z0+lift; k1, k2 = 12-ts, 12-tw; w = (Bq-ts*ms-tw*mw-k1*A)/(k1+k2); s = A+w; u, v = s-ms-ds, w-mw-dw
            return ms+u*co+v*si, mw-u*si+v*co
        e = .035
        def inside(s, w): return (w > p0+e+.11*noise(s*3, sd)*(p0 > -2.1)) & (w < p1-e+.11*noise(s*3, sd+1)) & (s > s0+e+.11*noise(w*2, sd+2)) & (s < s1-e+.11*noise(w*2, sd+3))
        on = inside(*at(-THICK-3)); MM[on] = 1; CC[on] = (34, 30, 27) if ext == 'TEM' else (70, 76, 88)                          # the dark under it
        for d in range(int(THICK*2), 0, -1):                                    # the broken face, from its foot up
            s, w = at(-d/2); on = inside(s, w); g = 122-5.5*d+14*np.sin(s*31+d)*np.cos(w*29+d*.7); col = np.dstack((g*1.02, g*.97, g*.88)); CC[on] = np.clip(col, 18, 200)[on]; MM[on] = 1
        s, w = at(0); on = inside(s, w); ss = np.clip(s, -.499, .499); px = np.floor(W/2+sg*24*(ss-w)).astype(int); py = np.floor(cy+12*(ss+w)).astype(int); ok = (px >= 0) & (px < W) & (py >= 0) & (py < H); v = np.zeros(on.shape, np.uint8); v[ok] = a[py[ok], px[ok]]
        on &= v > 0; shade = np.clip(1+.022*(ts+tw), .72, 1.22); CC[on] = np.clip(pal[v[on]]*shade, 0, 245); MM[on] = 1
        rim = on & ~inside(s+.05, w+.02); CC[rim] = CC[rim]*.45+np.array((176, 170, 158))*.55
    for _ in range(34):                                                         # lumps
        s, w, r = rnd.uniform(-.75, .75), rnd.uniform(-2.5, 2.4), rnd.uniform(.8, 2.6); x, y = sg*24*(s-w), 12*(s+w); e = ((gx-x)/r)**2+((gy-y+r*.4)/(r*.7))**2+.35*np.sin(gx*3+gy*2+s*9); on = e < 1
        if not on.any(): continue
        g = np.clip(150-34*(gy-y+r*.4)/r+10*rnd.uniform(-1, 1), 50, 205)[on]; C[on] = np.dstack((g, g*.96, g*.88))[0]; M[on] = 1
    al = M.reshape(FH, Q, FW, Q).mean((1, 3)); c = (C*M[..., None]).reshape(FH, Q, FW, Q, 3).sum((1, 3))/np.maximum(M.reshape(FH, Q, FW, Q).sum((1, 3)), 1e-3)[..., None]; return c, al
if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for ext in ('TEM', 'SNO'):
        paint = B.painter(ext)
        for name, to in (('BRIDGE', 'HBWRCK'), ('RAILBRDG', 'RBWRCK')): write_shp(os.path.join(out, to+'.'+ext), FW, FH, [paint(*heap(name, ext, ew, v)) for ew in (True, False) for v in range(3)])
        print(ext, 'written')
