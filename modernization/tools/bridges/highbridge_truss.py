"""Shape guide for the one-cell steel truss on the stock piers, and the compositing of the finished picture.

  py -I highbridge_truss.py guide            inputs/site_truss.png, inputs/guide_truss.png, inputs/guide_on_site.png
  py -I highbridge_truss.py place PICTURE OUT.png
s runs along the bridge in cells (24, 12 px), w across (-24, 12 px), z up, as in the engine. w = 0 is the deck's middle.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np
from PIL import Image, ImageDraw
import highbridge_narrow as N
G = N.G; KEY = (40, 96, 208); K = 8
S0 = (406, 177); BOX = (370, 128, 818, 380)            # place of s = 0, w = 0 at deck level; the crop that goes to Gemini (448 x 252)
HW, TOP, SPANS, L = .56, 31., 3, 5                     # half width to the steel, truss height px, spans of five cells
C = dict(steel=(92, 72, 58), lit=(140, 110, 88), dark=(50, 40, 34), deck=(104, 100, 94), deck2=(92, 88, 82), edge=(66, 60, 56), conc=(176, 174, 166), cside=(128, 126, 120), ctop=(200, 198, 190))
def site(): return N.strip(N.scene(False), [(-48, -28), (-20, 16)])
def make(near=False):
    """The guide; near=True draws only what stands between the viewer and the road, for cutting the picture."""
    x0, y0, x1, y1 = BOX; im = Image.new('RGB', ((x1-x0)*K, (y1-y0)*K), KEY); d = ImageDraw.Draw(im)
    P = lambda s, w, z: ((S0[0]-x0+24*(s-w))*K, (S0[1]-y0+12*(s+w)-z)*K)
    poly = lambda pts, c: d.polygon([P(*p) for p in pts], fill=C[c])
    def bar(a, b, t, c='steel'):
        (ax, ay), (bx, by) = P(*a), P(*b); n = max(((bx-ax)**2+(by-ay)**2)**.5, 1); u, v = -(by-ay)/n*t*K/2, (bx-ax)/n*t*K/2
        if v > 0: u, v = -u, -v
        d.polygon([(ax+u, ay+v), (bx+u, by+v), (bx-u, by-v), (ax-u, ay-v)], fill=C[c])
        d.polygon([(ax+u, ay+v), (bx+u, by+v), (bx+u*.3, by+v*.3), (ax+u*.3, ay+v*.3)], fill=C['lit'])
    def side(w, a):
        b = a+L; e = .10
        bar((a+e, w, 1), (b-e, w, 1), 3.4)
        bar((a+e, w, 1), (a+1, w, TOP), 3.0); bar((b-e, w, 1), (b-1, w, TOP), 3.0)
        for k in range(1, L): bar((a+k, w, 1), (a+k, w, TOP), 1.9)
        for p, q in ((1, 2), (4, 3)): bar((a+p, w, TOP), (a+q, w, 1), 1.5)
        bar((a+2, w, TOP), (a+3, w, 1), 1.3); bar((a+3, w, TOP), (a+2, w, 1), 1.3)
        bar((a+1, w, TOP), (b-1, w, TOP), 3.2)
    if not near:
        for n in range(SPANS): side(-HW, n*L)
    T = SPANS*L
    if not near:
        poly([(-.45, -HW, 0), (0, -HW, 0), (0, HW, 0), (-.45, HW, 0)], 'ctop'); poly([(T, -HW, 0), (T+.45, -HW, 0), (T+.45, HW, 0), (T, HW, 0)], 'ctop')   # end sills
        for k in range(T*2): poly([(k/2, -HW+.05, 0), (k/2+.5, -HW+.05, 0), (k/2+.5, HW-.05, 0), (k/2, HW-.05, 0)], 'deck' if k % 2 else 'deck2')
        for k in range(T*2+1): bar((k/2, -HW+.05, 0), (k/2, HW-.05, 0), .5, 'edge')
        poly([(0, HW, 1), (T, HW, 1), (T, HW, -7), (0, HW, -7)], 'dark')                 # floor girder
        for k in range(T+1): bar((k, HW, 0), (k, HW, -7), 1.0)
    for n in range(SPANS):
        for k in range(1, L): bar((n*L+k, -HW, TOP), (n*L+k, HW, TOP), 1.7)          # struts over the road
        bar((n*L+1, -HW, TOP-5), (n*L+1, HW, TOP-5), 1.5); bar((n*L+4, -HW, TOP-5), (n*L+4, HW, TOP-5), 1.5)
        side(HW, n*L)
    return im
def near_mask():
    a = np.asarray(make(True)); m = Image.fromarray(((a != KEY).any(-1)*255).astype(np.uint8)); m = m.resize((m.width//K, m.height//K), Image.BOX); return np.asarray(m) >= 60
def key(a):
    a = a.astype(np.float32); ex = a[..., 2]-np.maximum(a[..., 0], a[..., 1]); k = np.median(np.concatenate([a[:12].reshape(-1, 3), a[-12:].reshape(-1, 3)]), 0); f = k[2]-max(k[0], k[1])
    m = 1-np.clip((ex-.12*f)/(.70*f), 0, 1); fg = np.clip((a-(1-m[..., None])*k)/np.maximum(m[..., None], .25), 0, 255); fg[..., 2] = np.minimum(fg[..., 2], np.maximum(fg[..., 0], fg[..., 1])*1.10)
    return fg, m
def place(pic, out, gain=1.):
    """Puts a finished picture (any size, whole crop) on the site, at 1x and at 4x for looking at."""
    x0, y0, x1, y1 = BOX; res = []
    for k in (1, 4):
        fg, m = key(np.asarray(pic)); r = lambda q: np.asarray(Image.fromarray(q, 'F').resize(((x1-x0)*k, (y1-y0)*k), Image.BOX if pic.width > (x1-x0)*k else Image.LANCZOS))
        al = np.clip(r(m), 0, 1); col = np.stack([r(fg[..., i]*m) for i in range(3)], -1)/np.maximum(al, 1e-3)[..., None]
        b = Image.new('RGB', site().size, (60, 78, 96)); s = site(); b.paste(s, (0, 0), s); b = b.resize((b.width*k, b.height*k), 0); a = np.asarray(b).astype(np.float32).copy()
        v = a[y0*k:y1*k, x0*k:x1*k]; v[:] = v*(1-al[..., None])+np.clip(col*gain, 0, 255)*al[..., None]; res.append(Image.fromarray(a.astype(np.uint8)))
    res[0].save(out); res[1].crop((330*4, 90*4, 900*4, 430*4)).resize((1710, 1020), Image.LANCZOS).save(out.replace('.png', '_big.png'))
if __name__ == '__main__':
    if sys.argv[1] == 'guide':
        site().save(os.path.join(G, 'inputs', 'site_truss.png')); im = make(); g = im.resize((im.width//2, im.height//2), Image.LANCZOS); g.save(os.path.join(G, 'inputs', 'guide_truss.png')); place(im, os.path.join(G, 'inputs', 'guide_on_site.png')); print(g.size)
    else: place(Image.open(sys.argv[2]).convert('RGB'), sys.argv[3])
