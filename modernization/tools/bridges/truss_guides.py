"""Shape guides for Gemini of the one-lane truss and of the wrecks of both narrow elevated bridges.

  py -I truss_guides.py      writes inputs/guide2_intact.png, guide2_cracked.png, guide2_wreck.png (2560 x 1440, BOX 427 x 240 game pixels)

The frame comes in two halves, drawn apart: far side with road and floor girder, near side with the struts over the road. s runs along the
bridge in cells, w across, z up in pixels, as in the engine. Places of the items: ITEMS, the pixel of s = 0, w = 0, z = 0.
"""
import math, os
import numpy as np
from PIL import Image, ImageDraw
G = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'graphics', 'highbridge_narrow')
KEY = (40, 96, 208); K = 12; W, H = 1280/3, 240.; HW, TOP, L = .64, 49., 5
ITEMS = {('ew', 0): (44, 74), ('ew', 1): (44, 168), ('ns', 0): (W-44, 74), ('ns', 1): (W-44, 168)}
C = dict(steel=(84, 66, 54), lit=(128, 102, 84), dark=(48, 38, 32), deck=(112, 108, 102), deck2=(98, 94, 88), edge=(64, 58, 54), conc=(176, 174, 166), cside=(120, 118, 112), tar=(74, 74, 76), rust=(140, 78, 44), hole=(40, 96, 208))
class Pen:
    def __init__(s): s.im = Image.new('RGB', (int(W*K), int(H*K)), KEY); s.d = ImageDraw.Draw(s.im); s.warp = None
    def at(s, ax, half): s.sg = 1 if ax == 'ew' else -1; s.o = ITEMS[ax, half]; s.warp = None
    def P(s, a, w, z):
        if s.warp: a, w, z = s.warp(a, w, z)
        return (s.o[0]+s.sg*24*(a-w))*K, (s.o[1]+12*(a+w)-z)*K
    def poly(s, pts, c): s.d.polygon([s.P(*p) for p in pts], fill=C[c])
    def bar(s, a, b, t, c='steel'):
        n = 8 if s.warp else 1; q = [s.P(*[a[i]+(b[i]-a[i])*k/n for i in range(3)]) for k in range(n+1)]
        for (ax, ay), (bx, by) in zip(q, q[1:]):
            m = max(math.hypot(bx-ax, by-ay), 1); u, v = -(by-ay)/m*t*K/2, (bx-ax)/m*t*K/2
            if v > 0: u, v = -u, -v
            s.d.polygon([(ax+u, ay+v), (bx+u, by+v), (bx-u, by-v), (ax-u, ay-v)], fill=C[c])
            if t > 1.4: s.d.polygon([(ax+u, ay+v), (bx+u, by+v), (bx+u*.45, by+v*.45), (ax+u*.45, ay+v*.45)], fill=C['lit' if c == 'steel' else 'steel'])
def side(p, w, gone=(), bent=()):
    e = .06; p.bar((e, w, 1), (L-e, w, 1), 4.2); B = lambda n: .16 if n in bent else 0
    for k in range(1, L):
        if ('u', k) not in gone: p.bar((k, w, 1), (k+B(('u', k)), w, TOP), 3.)
    for n, (q, r) in enumerate(((1, 2), (4, 3), (2, 3), (3, 2))):
        if ('d', n) not in gone: p.bar((q, w, TOP), (r+B(('d', n)), w, 2), 2.3)
    p.bar((e, w, 1), (1, w, TOP), 4.2); p.bar((L-e, w, 1), (L-1, w, TOP), 4.2); t = 5 if ('t', 0) in bent else 0
    for k in range(1, L-1): p.bar((k, w, TOP-(t if k == 2 else 0)), (k+1, w, TOP-(t if k == 1 else 0)), 4.4)
def road(p, holes=()):
    for k in range(L*2): p.poly([(k/2, -HW+.05, 0), (k/2+.5, -HW+.05, 0), (k/2+.5, HW, 0), (k/2, HW, 0)], 'deck' if k % 2 else 'deck2')
    for k in range(L*2+1): p.bar((k/2, -HW+.05, 0), (k/2, HW-.02, 0), .5, 'edge')
    for a, w, r in holes:
        n = 11; p.poly([(a+r*(1+.35*math.sin(5*i+a*9))*math.cos(i*2*math.pi/n), w+r*(1+.3*math.cos(7*i))*math.sin(i*2*math.pi/n), 0) for i in range(n)], 'hole')
def girder(p):
    p.poly([(0, HW, 1.5), (L, HW, 1.5), (L, HW, -9), (0, HW, -9)], 'dark'); p.bar((0, HW, 1), (L, HW, 1), 1.6); p.bar((0, HW, -9), (L, HW, -9), 1.2)
    for k in range(L*2+1): p.bar((k/2, HW, 0), (k/2, HW, -9), .9)
def struts(p, gone=()):
    for k in range(1, L):
        if k in gone: continue
        p.bar((k, -HW, TOP), (k, HW, TOP), 2.6)
        if k in (1, L-1):
            p.bar((k, -HW, TOP-9), (k, HW, TOP-9), 1.9)
            for i in range(6): a, b = -HW+i*HW/3, -HW+(i+1)*HW/3; p.bar((k, a, TOP-(0 if i % 2 else 9)), (k, b, TOP-(9 if i % 2 else 0)), 1.1)
def sheet(cracked):
    p = Pen(); far = ((('d', 1),), (('u', 3), ('d', 2))); near = ((('d', 2), ('u', 3)), (('d', 0), ('t', 0))) if cracked else ((), ()); far = far if cracked else ((), ())
    for ax in ('ew', 'ns'):
        p.at(ax, 0); side(p, -HW, *far); road(p, ((1.4, .1, .2), (3.2, -.2, .3), (3.9, .3, .15)) if cracked else ()); girder(p)
        p.at(ax, 1); struts(p, (3,) if cracked else ()); side(p, HW, *near)
    return p.im
def wreck():
    p = Pen(); rnd = np.random.RandomState(4)
    for ax in ('ew', 'ns'):
        p.at(ax, 0)
        def warp(a, w, z):                                                      # fallen flat, racked over to the near side, broken in the middle
            h = -1 if a < 2.45 else 1; k = z/TOP; f = .10*math.sin(a*2.9+w*2)
            return a+h*.08+k*.25*h, w+.10*h+k*(.80+.18*h)+f*k, 2+abs(a-2.5)*1.2+k*(8+3*math.sin(a*4.1))
        p.warp = warp
        for k in range(L*2):
            if k in (3,): continue
            j = rnd.rand(4)*.12-.06; p.poly([(k/2+.04+j[0], -HW+.08, 0), (k/2+.47+j[1], -HW+.08, 0), (k/2+.47+j[2], HW-.06, 0), (k/2+.04+j[3], HW-.06, 0)], 'deck' if k % 2 else 'deck2')
        for r in ((0, 2.35), (2.6, 5)): p.bar((r[0], HW, 0), (r[1], HW, 0), 5, 'dark'); p.bar((r[0], -HW, 0), (r[1], -HW, 0), 3.4)
        for w, g in ((-HW, (2,)), (HW, (3,))):
            for k in range(1, L):
                if k not in g: p.bar((k, w, 1), (k, w, TOP), 2.8)
            p.bar((.1, w, 1), (1, w, TOP), 3.8); p.bar((4.9, w, 1), (4, w, TOP), 3.8); p.bar((1, w, TOP), (2.3, w, TOP), 4); p.bar((2.75, w, TOP), (4, w, TOP), 4); p.bar((1, w, TOP), (2, w, 1), 2.1); p.bar((4, w, TOP), (3, w, 1), 2.1)
        for k in (1, 2, 4): p.bar((k, -HW, TOP), (k, HW, TOP), 2.2)
        p.at(ax, 1); w0, w1 = -1.35, .35                                        # the concrete deck, four and a half cells of it, two lanes wide
        for a0, a1, dz, dw, top in ((.1, 1.15, 5, .05, 'tar'), (1.25, 2.1, 2, -.12, 'tar'), (2.25, 3.2, 3, .14, 'tar'), (3.35, 4.7, 6, -.05, 'tar')):
            mid = (w0+w1)/2+dw+rnd.rand()*.3-.15; edges = [(w0+dw, mid-.05), (mid+.06, w1+dw)]
            for n, (u, v) in enumerate(edges):
                j = rnd.rand(4)*.22-.11; z = dz+(2 if n else 0); t = [(a0+j[0], u, z), (a1+j[1], u, z-2), (a1+j[2], v, z+1), (a0+j[3], v, z-1)]; low = [(x, y, q-6) for x, y, q in t]
                p.poly([t[3], t[2], low[2], low[3]], 'cside'); p.poly([t[1], t[2], low[2], low[1]], 'conc'); p.poly(t, top); p.bar(t[0], t[1], 1., 'conc'); p.bar(t[3], t[2], 1.4, 'conc')
                for q in range(3): f = (q+.5)/3; y = u+(v-u)*f; p.bar((a1+.02, y, z-3), (a1+.22, y+.06*(q-1), z-6), .8, 'rust')
        for _ in range(46):
            a, w = rnd.rand()*4.9-.05, w0-.15+rnd.rand()*(w1-w0+.3); r = .04+.09*rnd.rand(); h = rnd.rand()*3+2
            p.poly([(a-r, w, h), (a, w-r, h), (a+r, w, h), (a, w+r, h)], 'conc'); p.poly([(a-r, w, h), (a, w+r, h), (a, w+r, 0), (a-r, w, 0)], 'cside')
    return p.im
if __name__ == '__main__':
    for n, im in (('intact', sheet(False)), ('cracked', sheet(True)), ('wreck', wreck())): im.resize((2560, 1440), Image.LANCZOS).save(os.path.join(G, 'inputs', 'guide2_%s.png' % n))
