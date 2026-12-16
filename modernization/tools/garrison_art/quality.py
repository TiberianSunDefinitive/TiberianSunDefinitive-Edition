"""quality.py: the three goals as numbers, next to the owner's reference building (GAPLUG, the GDI Upgrade Center).

  teeth  stair-steps of the 1x sprite left in the picture   (reference 1.2; 1.3 and up = visible)
  grain  fine texture on surfaces (cameo style guide sec. 4) low = airbrushed or painted, high = noisy
  flat   % of surface with no texture at all
  fit    likeness to the original's edges (fit.py score)
"""
import json, os, sys, glob
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import destair as D
REF = 'F:/SUN-DEV/modernization/graphics/building_upscales/fitted/GAPLUG/GAPLUG_neutral_4x.png'


def grain(rgba, acc=None):
    f = np.asarray(rgba, np.float32); L = f[..., 0] * .299 + f[..., 1] * .587 + f[..., 2] * .114
    ok = ndi.binary_erosion(f[..., 3] > 250, iterations=4)
    if acc is not None: ok &= ndi.maximum_filter(acc, 5) < 20
    g = np.hypot(ndi.sobel(L, 0), ndi.sobel(L, 1)) / 8
    hp = L - ndi.gaussian_filter(L, 1.)
    s = ok & (g < 20)
    return float(np.sqrt((hp[s] ** 2).mean())), float(100 * (g[ok] < 3).mean())


def row(d):
    m = np.asarray(Image.open(d + '/master4x.png')); a = np.asarray(Image.open(d + '/accent4x.png'))
    return D.teeth(m), *grain(m, a), json.load(open(d + '/fit.json'))['score']


if __name__ == '__main__':
    r = np.asarray(Image.open(REF).convert('RGBA')); print('%-16s teeth %.2f grain %.1f flat %.0f%%' % ('GAPLUG', D.teeth(r), *grain(r)))
    for p in sys.argv[1:]:
        for d in sorted(glob.glob(p)): print('%-16s teeth %.2f grain %.1f flat %.0f%% fit %.2f' % (os.path.basename(d), *row(d)))
