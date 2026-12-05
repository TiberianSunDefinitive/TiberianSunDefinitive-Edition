import sys, json, os; sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from comp import *
from PIL import Image
from scipy.ndimage import uniform_filter, binary_opening, label
Ps = np.load('pal_sno.npy').astype(np.float64) / 255.0
Pt = np.load('pal_tem.npy').astype(np.float64) / 255.0
NONE, ROCK, ICE, WATER, FOAM = 0, 1, 2, 3, 4
COL = {ROCK: (150, 80, 20), ICE: (0, 220, 220), WATER: (0, 70, 255), FOAM: (255, 255, 255)}
def feats(P, idx):
    c = P[np.maximum(idx, 0)]
    lum = c @ np.array([0.299, 0.587, 0.114])
    s = np.maximum(c.sum(-1), 0.02)
    bb = (c[..., 2] - c[..., 0]) / s
    hi = c.max(-1); lo = c.min(-1)
    sat = (hi - lo) / np.maximum(hi, 0.02)
    return lum, bb, sat
def smooth(a, m, k):
    s = uniform_filter(np.where(m, a, 0.0), k, mode='constant'); n = uniform_filter(m.astype(float), k, mode='constant')
    return np.where(m, s / np.maximum(n, 1e-6), 0)
def temperate_water(name, shape, sx0, sy0):
    idx, part, sub, x0, y0, recs = composite(name, 'tem')
    lum, bb, sat = feats(Pt, idx); m = idx > 0
    c = Pt[np.maximum(idx, 0)]; s = np.maximum(c.sum(-1), 0.02)
    w = ((lum > 0.30) & ((c[..., 0] - c[..., 2]) / s < 0.06)) | ((bb > 0.12) & (lum > 0.10))
    w = smooth(w.astype(float), m, 5) > 0.5
    o = np.zeros(shape, bool)
    dx, dy = x0 - sx0, y0 - sy0
    for y in range(w.shape[0]):
        yy = y + dy
        if 0 <= yy < shape[0]:
            for x in range(w.shape[1]):
                xx = x + dx
                if 0 <= xx < shape[1]: o[yy, xx] = w[y, x]
    return o
def auto(name):
    idx, part, sub, x0, y0, recs = composite(name, 'sno')
    m = idx > 0
    lum, bb, sat = feats(Ps, idx)
    out = np.zeros(idx.shape, np.uint8)
    L = np.zeros(idx.shape); B = np.zeros(idx.shape); S = np.zeros(idx.shape)
    for p, k in ((1, (3, 5)), (2, (7, 3))):   # diamonds: wide; upright images: taller than wide (streaks)
        mm = m & (part == p)
        L += np.where(mm, smooth(lum, mm, k), 0); B += np.where(mm, smooth(bb, mm, k), 0); S += np.where(mm, smooth(sat, mm, k), 0)
    tw = temperate_water(name, idx.shape, x0, y0)
    rock = (L < 0.32) & (B < 0.035)
    water = (L < 0.47) & ~rock
    bright = ~rock & ~water
    foam = bright & (B < 0.075) & (S < 0.30)
    ice = bright & ~foam
    out[m & rock] = ROCK; out[m & water] = WATER; out[m & foam] = FOAM; out[m & ice] = ICE
    # Where the temperate piece paints rock, the snow piece's bright pixels are ice and snow, not foam.
    out[m & foam & ~tw] = ICE
    out[m & water & ~tw & (part == 2)] = ICE
    return out, idx, part, sub, x0, y0, recs, tw
def colorize(cls):
    o = np.zeros(cls.shape + (4,), np.uint8)
    for k, c in COL.items():
        o[cls == k] = c + (255,)
    return o
if __name__ == '__main__':
    os.makedirs('auto', exist_ok=True)
    for n in TILES:
        cls = auto(n)[0]
        Image.fromarray(colorize(cls)).save('auto/%s.png' % n)
    print('ok')
