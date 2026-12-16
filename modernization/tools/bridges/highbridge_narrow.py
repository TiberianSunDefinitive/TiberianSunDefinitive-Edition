"""Narrow the stock elevated road bridge by taking strips out along its length (mock-up stage, scene from NOD2A).

c = y - x/2 is constant along the bridge; one cell across is 24 steps of c and moves the near side by (24, -12) px.
two():  strips [-21,-9) and [9,21) go, with the dashed lines: one lane each side, three cells become two.
site(): the deck pieces and [-48, 24) go: the empty crossing, with the stock abutments and piers, for the one-cell truss.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np
from PIL import Image
import highbridge_ref as H
G = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'graphics', 'highbridge_narrow')
BOX = ('NOD2A.MAP', 29, 50, 55, 66)
def strip(im, cuts):
    a = np.asarray(im); h, w = a.shape[:2]; Y, X = np.mgrid[:h, :w]; c = np.floor(Y-X/2-C0).astype(int); out = a.copy()*0; s = 0; lo = -10**6
    for c0, c1 in cuts+[(10**6, 0)]:
        m = (c >= lo) & (c < c0) & (a[..., 3] > 0); y, x = Y[m]-s//2, X[m]+s; k = (y >= 0) & (x < w); out[y[k], x[k]] = a[m][k]; s += c1-c0; lo = c1
    return Image.fromarray(out)
def scene(deck=True):
    f = H.lcw
    if not deck:
        old = H.pack; H.pack = lambda *a: bytes(262144); im = H.draw(*BOX); H.pack = old; return im
    return H.draw(*BOX)
def find_c0():                                        # the yellow line's middle is c = 0
    a = np.asarray(scene()).astype(int); h, w = a.shape[:2]; Y, X = np.mgrid[:h, :w]; y = (a[..., 0]-a[..., 2] > 45) & (a[..., 2] < 60) & (a[..., 3] > 0)
    import collections
    g = (abs(a[..., 0]-a[..., 2]) < 14); c = np.floor(Y-X/2).astype(int); best = None
    for k in range(int(c.min())+30, int(c.max())-30):
        d = lambda q: (c == q) & (a[..., 3] > 0)
        v = sum(int((y & d(k+j)).sum()) for j in (-2, -1, 0, 1))-sum(int((y & d(k+j)).sum()) for j in (-7, -6, 6, 7))
        v += sum(int((g & d(k+j)).sum()) for j in (-10, -9, -6, 6, 9, 10))/6
        if best is None or v > best[0]: best = (v, k)
    return best[1]
C0 = 0; C0 = find_c0()
if __name__ == '__main__':
    print('c0', C0); s = scene(); s.save(os.path.join(G, 'inputs', 'scene_stock.png'))
    strip(s, [(-21, -9), (9, 21)]).save(os.path.join(G, 'inputs', 'scene_two.png'))
    strip(scene(False), [(-48, 24)]).save(os.path.join(G, 'inputs', 'site_one.png'))
    for n in ('scene_stock', 'scene_two', 'site_one'): i = Image.open(os.path.join(G, 'inputs', n+'.png')); print(n, i.size, i.getbbox())
