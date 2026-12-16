"""CITY16: the empty strip along the cornice (former house-colour line) gets the concrete of the cornice below it."""
import os, shutil
from cp_lib import *
K = 'CITY16_T0'
d = f'{G}/clean/{K}'; b = f'{G}/superseded/clean_strip/{K}'
if not os.path.exists(b): shutil.copytree(d, b)
src = np.asarray(Image.open(f'{b}/master4x.png').convert('RGBA')).astype(float); H, W = src.shape[:2]; out = src.copy()
# polygon of a strip with its outline, and where its concrete comes from (dx, dy)
bars = [
    ([(495.9, 246.2), (604.8, 191.2), (605.9, 192), (606, 201.2), (496.6, 255.4), (495.6, 254)], [(0, 11)]),
    ([(160.6, 78.6), (163, 77.8), (200.5, 96.4), (203.8, 111.2), (160.6, 91.6)], [(0, 17)]),
    ([(207.5, 101.6), (210, 101.2), (253, 121.8), (253, 136), (207.3, 116.4)], [(0, 15)]),
    ([(259.4, 130.4), (262, 129.6), (417.3, 205.4), (417.3, 218.4), (259, 142.4)], [(0, 16)]),
    ([(444.5, 224.4), (447, 223.8), (489.4, 241.6), (489.4, 254.6), (444, 233.4)], [(0, 16)]),
]
for pts, [(dx, dy)] in bars:
    c = cover(W, H, pts); ys, xs = np.nonzero(c)
    for y, x in zip(ys, xs):
        sx, sy = x + dx, y + dy
        p = src[sy, sx, :3]
        if 355 < x:                                   # crack in the cornice under this stretch: take the concrete further along the slope
            t = min(1, (x - 355) / 8) if x < 420 else 0
            p = p * (1 - t) + src[min(sy - 29, H - 1), sx - 60, :3] * t if t else p
        if 222 < x < 260 and y < 136:
            t = min(1, (x - 222) / 8); p = p * (1 - t) + src[sy - 15, sx - 30, :3] * t
        out[y, x, :3] = out[y, x, :3] * (1 - c[y, x]) + p * c[y, x]
# the square end of the second bar left a step in the roof edge that the sprite does not have: the edge runs on to the next stretch, the crack below stays
c = cover(W, H, [(250, 120.2), (253, 121.6), (263.4, 130.2), (259.5, 130.2), (256, 132.4), (253, 134.4), (250, 134.4)])
for y, x in zip(*np.nonzero(c)): out[y, x, :3] = out[y, x, :3] * (1 - c[y, x]) + src[y + 13, x - 22, :3] * c[y, x]
out = out.round().clip(0, 255).astype('uint8')
Image.fromarray(out).save(f'{d}/master4x.png')
old = np.asarray(Image.open(f'{G}/fitted/{K}/master4x.png').convert('RGBA')); m = np.asarray(Image.open(f'{b}/mask.png').convert('L'))
Image.fromarray(np.where((src.astype('uint8') != out).any(-1), 255, m).astype('uint8')).save(f'{d}/mask.png')
