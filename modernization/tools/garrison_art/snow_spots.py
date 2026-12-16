"""snow_spots.py : spot repairs of ABAN14_A0 and ABAN15_A0 (snow_faults.json), no new drawing. trial/<KEY>_ice -> trial/<KEY>_hs. master4x pixels."""
import json, os, shutil, sys
import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/trial/'


def soft(p, h, w, s=6):
    im = Image.new('L', (w * s, h * s), 0); ImageDraw.Draw(im).polygon([((p[i] + .5) * s, (p[i + 1] + .5) * s) for i in range(0, len(p), 2)], fill=255)
    return np.asarray(im, np.float32).reshape(h, s, w, s).mean((1, 3)) / 255


def load(k):
    d = G + k + '_ice/'; return np.asarray(Image.open(d + 'master4x.png').convert('RGBA'), np.float32).copy(), np.asarray(Image.open(d + 'accent4x.png').convert('L'), np.float32).copy()


def save(k, m, a):
    o = G + k + '_hs/'; os.makedirs(o, exist_ok=True); Image.fromarray(m.round().clip(0, 255).astype(np.uint8)).save(o + 'master4x.png')
    Image.fromarray(a.round().clip(0, 255).astype(np.uint8)).save(o + 'accent4x.png'); f = json.load(open(G + k + '_ice/fit.json')); f['spots'] = 'snow_spots.py'; json.dump(f, open(o + 'fit.json', 'w'))


def put(m, p, col, al=1.):
    e = soft(p, *m.shape[:2])[..., None] * al; m[..., :3] = m[..., :3] * (1 - e) + np.array(col, np.float32) * e


def wood(m, a, box, tone):
    """Colour key left in a board -> the wood of the boards beside it (same light and grain)."""
    x0, y0, x1, y1 = box; t = m[y0:y1, x0:x1]; k = a[y0:y1, x0:x1]; r, g, b = t[..., 0], t[..., 1], t[..., 2]; g0 = np.minimum(r, b) - g
    q = ((r - g > 1.2 * np.maximum(g - b, 0) + 6) & (b > g - 4)) | (g0 > 5); q = ndi.gaussian_filter(ndi.binary_dilation(q, iterations=1).astype(np.float32), .6)[..., None] * (k < 90)[..., None]
    L = (t[..., :3] @ np.array([.3, .59, .11], np.float32))[..., None]; t[..., :3] = t[..., :3] * (1 - q) + q * (L * 1.08 + 4) * np.array(tone, np.float32); k[q[..., 0] > .5] = 0


def k14():
    m, a = load('ABAN14_A0'); h, w = a.shape; rng = np.random.default_rng(3)
    wood(m, a, (206, 99, 247, 136), (1.22, .95, .62)); wood(m, a, (173, 92, 200, 103), (1.22, .95, .62)); src = m.copy()
    ws = soft((165,69.3, 254,112.9, 254,160, 225,160, 165,114), h, w); wall = ws > 0
    obj = np.maximum.reduce([soft(p, h, w) for p in [(176,80, 195.5,89.5, 195.5,126, 176,116.6), (174,94.3, 196.5,95.6, 198.2,101.4, 175.4,100.2), (208.4,95.6, 246.2,113.8, 246.2,135.4, 241.5,137.2, 208.4,121)]])
    bag = ndi.binary_opening((src[..., 0] - src[..., 2] > 14) & (np.mgrid[:h, :w][0] > 118), iterations=2); bag = ndi.binary_fill_holes(ndi.binary_dilation(bag, iterations=4)) & ~(obj > .02)
    solid = src[..., 3] > 250; L = src[..., :3].mean(-1); bag = ndi.binary_opening(bag & (L < 168), iterations=2); lb, _ = ndi.label(bag); sz = np.bincount(lb.ravel()); sz[0] = 0; bag = ndi.binary_dilation(lb == sz.argmax(), iterations=1)
    bag |= ndi.binary_dilation(bag, iterations=2) & (L < 120); free = wall & ~bag & solid
    dis = (L < 186) | (L > 231) | (ndi.gaussian_filter(np.abs(L - ndi.median_filter(L, 7)), 1.5) > 2.5) | ndi.binary_dilation(obj > 0, iterations=2)
    good = free & ~dis; print('14: clean wall', good.sum(), 'to fill', (free & ~good).sum(), 'tone', src[good][:, :3].mean(0))
    num = np.stack([ndi.gaussian_filter(src[..., c] * good, 8) for c in range(3)], -1); den = ndi.gaussian_filter(good.astype(np.float32), 8)[..., None]; tone = num / np.maximum(den, 1e-5)
    res = (src[..., :3] - tone)[good]; n = ndi.gaussian_filter(rng.normal(size=(h, w)), .7); tone += (n / n.std() * min(float(res.std()), 2.5))[..., None]
    e = (free & ~good & (den[..., 0] > 1e-5)).astype(np.float32); e = np.clip(ndi.gaussian_filter(e, .6), 0, 1) * free * (1 - obj) * ws; e = e[..., None]
    m[..., :3] = m[..., :3] * (1 - e) + tone * e; a *= 1 - e[..., 0]
    save('ABAN14_A0', m, a)


def k15():
    m, a = load('ABAN15_A0'); h, w = a.shape; src, sa = m.copy(), a.copy()
    e = soft((187.8,110, 201.2,115.8, 201.2,125.5, 187.8,122.5), h, w); dy = 20                       # sound lower part of the plate, again above the board
    m[..., :3] = m[..., :3] * (1 - e[..., None]) + np.roll(src, -dy, 0)[..., :3] * e[..., None]; a = a * (1 - e) + np.roll(sa, -dy, 0) * e
    wood(m, a, (184, 119, 206, 140), (1.3, .95, .5))
    put(m, (209.5,131, 221,131.2, 221,139, 209.5,139.4), (34,33,34)); put(m, (210,137.6, 213,136.2, 217,136.4, 221,138, 221,139, 210,139.4), (214,222,230))
    roof = soft((150,86, 178,32, 262,64, 232,108), h, w); L = (src[..., :3] @ np.array([.3, .59, .11], np.float32)); q = (roof > .5) & (L < 135) & (src[..., 2] - src[..., 0] > 5); q = ndi.gaussian_filter(q.astype(np.float32), 1)[..., None] * np.clip((150 - L) / 25, 0, 1)[..., None]
    c = ndi.gaussian_filter(L, 3.2); g = np.clip(56 + (L - c) * 1.1, 14, 92)[..., None]           # the cloud goes, the rows of shingles stay
    g = g * np.array([1.02, 1., .97], np.float32); m[..., :3] = m[..., :3] * (1 - q) + g * q
    save('ABAN15_A0', m, a)


k14(); k15()
