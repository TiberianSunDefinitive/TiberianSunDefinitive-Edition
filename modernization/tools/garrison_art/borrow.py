"""borrow.py KEY DIR OTHER: one part of a second drawing of the same plan into a finished one (both fitted, so they share the canvas).

Two drawings of one plan differ only in what each got wrong. `borrow` in plans.py = polygons (plan coordinates) taken from OTHER. Runs after
match_tone.py on both. The seam lies inside an even surface and is 2 texels wide; the tone around the part is matched once, as a whole.
"""
import os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plan_guide as G
from plans import PLANS


def main(key, d, other):
    *_, o, x0, y0 = G.sprite(key); m, b = (np.asarray(Image.open(x + '/master4x.png')).astype(np.float32) for x in (d, other)); h, w = m.shape[:2]
    for q in PLANS[key]['borrow']:
        z = np.zeros((h, w), np.uint8); cv2.fillPoly(z, [np.round((np.array(q, float).reshape(-1, 2) + [x0 * 8, y0 * 8]) * 8).astype(int)], 1, cv2.LINE_8, 4); z = z > 0
        ring = z & ~ndi.binary_erosion(z, iterations=3); g = (np.median(m[ring, :3], 0) + 2) / (np.median(b[ring, :3], 0) + 2)
        a = ndi.gaussian_filter(ndi.binary_erosion(z).astype(np.float32), 1.)[..., None]; m[..., :3] = m[..., :3] * (1 - a) + b[..., :3] * np.clip(g, .8, 1.25) * a; print(key, 'borrowed', int(z.sum()), 'texels, tone', g.round(2))
    Image.fromarray(m.clip(0, 255).astype(np.uint8)).save(d + '/master4x.png')


if __name__ == '__main__': main(*sys.argv[1:4])
