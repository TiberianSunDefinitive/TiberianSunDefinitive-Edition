"""combine_last.py: the last five _T0 buildings, each put together from its own drawings (same canvas) plus small retouches. Out: trial/<KEY>_r_final."""
import os, shutil
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
T = 'F:/SUN-DEV/modernization/graphics/garrison_art/trial/'
load = lambda k, t: np.asarray(Image.open(f'{T}{k}_r_{t}/master4x.png').convert('RGBA')).astype(np.float32)
def mask(m, q, s=.7):
    z = np.zeros(m.shape[:2], np.uint8); cv2.fillPoly(z, [np.array(q, np.int32)], 1); return ndi.gaussian_filter(z.astype(np.float32), s)[..., None]
def put(m, b, q, s=.7): a = mask(m, q, s); return m * (1 - a) + b * a
def wall(m, q, dx, dy, s=1.):
    b = np.roll(m, (-dy, -dx), (0, 1)); z = mask(m, q, 0.01)[..., 0] > .5; ring = ndi.binary_dilation(z, iterations=4) & ~ndi.binary_dilation(z, iterations=1)
    L = m[..., :3].mean(-1); ok = ring & (L > np.percentile(L[ring], 45)); g = np.median(m[ok, :3], 0) / np.median(b[z, :3], 0); b = b.copy(); b[..., :3] *= g; return put(m, b, q, s)
def save(k, base, m):
    d = f'{T}{k}_r_final'; os.makedirs(d, exist_ok=True)
    for f in ('accent4x.png', 'fit.json'): shutil.copy(f'{T}{k}_r_{base}/{f}', d)
    Image.fromarray(m.clip(0, 255).round().astype(np.uint8)).save(d + '/master4x.png')

m = load('CITY06_T0', 'old5'); m = wall(m, [(424, 300), (443, 301), (443, 321), (424, 312)], 0, -21)
save('CITY06_T0', 'old5', m)
m = load('CITY13_T0', 'old5'); m = wall(m, [(246, 174), (272, 184), (272, 204), (268, 206), (259, 199), (246, 196)], 22, 26, 1.)
z = (m[..., 2] - m[..., 0] > 34) & (m[..., 3] > 200) & (np.arange(m.shape[0])[:, None] < 320); z = ndi.binary_dilation(ndi.binary_opening(z, iterations=1), iterations=2)
a = ndi.gaussian_filter(z.astype(np.float32), .6)[..., None] * .8; m[..., :3] = m[..., :3] * (1 - a) + a * np.array([24, 26, 34]); save('CITY13_T0', 'old5', m)
m = load('CITY11_T0', 'old3'); a = mask(m, [(387, 190), (398, 190), (398, 372), (387, 372)], .8); v = np.clip((np.arange(m.shape[0]) - 175) / 25, 0, 1)[:, None, None]; m[..., :3] *= 1 + .95 * a * v; 
import sys, json; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import prep as P   # broad light and dark from the sprite
f = json.load(open(T + 'CITY11_T0_r_old3/fit.json')); o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0).repeat(4, 0).repeat(4, 1).astype(np.float32)
W = np.array([.3, .59, .11]); acc = np.asarray(Image.open(T + 'CITY11_T0_r_old3/accent4x.png').convert('L')) > 20; ok = ((o[..., 3] > 0) & (m[..., 3] > 200) & ~acc).astype(np.float32)
bl = lambda a, sg: ndi.gaussian_filter(a * ok, sg) / (ndi.gaussian_filter(ok, sg) + 1e-3); a_, b_ = (o[..., :3] @ W), (m[..., :3] @ W)
gn = (bl(a_, 7) + 12) / (bl(b_, 7) + 12); gn = np.clip(gn, .42, 1.35) ** .85; yy = np.arange(m.shape[0])[:, None]; st = np.clip((335 - yy + (np.arange(m.shape[1])[None] - 180) * .12) / 25, 0, 1) * ok
m[..., :3] *= (1 + (gn - 1) * ndi.gaussian_filter(st, 1.))[..., None]
save('CITY11_T0', 'old3', m)
m = load('CA0010_T0', 'CA0010_T0'); b = load('CA0010_T0', 'old5'); m = put(m, b, [(291, 68), (312, 68), (312, 128), (291, 128)]); m = wall(m, [(303, 112), (310, 112), (310, 122), (303, 122)], 8, 3, .5); 
for y in (167, 182):   # sprite: three rings, at 162, 178, 194
    q = [(292, y), (312, y), (312, y + 9), (292, y + 9)]; side = np.roll(m, (9, -19), (0, 1)); rod = np.roll(m, -(207 - y), 0); m = put(m, side, q, .5); m = put(m, rod, [(299, y - 1), (303, y - 1), (303, y + 10), (299, y + 10)], .3)
lab, n = ndi.label(m[..., 3] > 12); sz = np.bincount(lab.ravel()); box = np.zeros(lab.shape, bool); box[236:290, 385:455] = True
for i in np.unique(lab[box]):
    if i and sz[i] < 400: m[lab == i, 3] = 0
save('CA0010_T0', 'CA0010_T0', m)
m = load('CA0002_T0', 'old3'); n = load('CA0002_T0', 'CA0002_T0'); o = load('CA0002_T0', 'old5')
m = put(m, n, [(176, 45), (312, 45), (312, 84), (366, 84), (366, 105), (380, 105), (380, 114), (242, 114), (232, 156), (176, 156)]); m = put(m, n, [(312, 113), (384, 113), (384, 197), (312, 197)])
m = put(m, o, [(289, 170), (314, 170), (314, 204), (304, 203), (294, 196), (289, 190)]); m[..., 3:] *= 1 - mask(m, [(294, 197), (313, 197), (313, 206), (302, 205), (298, 203)], .3); m[198:204, 293:299, 3] *= (m[198:204, 293:299, :3].min(-1) < 150)
r = np.clip((np.arange(m.shape[1]) - 415) / 26, 0, 1) * (np.arange(m.shape[1]) < 441); g = np.median(m[70:105, 443:452, :3], (0, 1)) / np.median(m[70:105, 430:440, :3], (0, 1)); m[64:110, :, :3] *= 1 + r[None, :, None] * (g - 1)
save('CA0002_T0', 'old3', m)
