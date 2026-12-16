"""painterly.py DIR ...: soft colour clouds (brush, airbrush) as a number.

cloud  = colour change over 5 to 14 texels / colour change over 1 to 2 texels, hue and saturation only (Lab a, b), on the opaque
         building without its house colour. Rendered material changes colour piece by piece (board, stone, joint: sharp);
         an airbrushed stain or a snow smear changes it slowly.
mid    = the first of the two alone. light = the same ratio for lightness (windows and bands count in it: compare one building only).
Seen on 2026-12-15: farms and tower from soft sheets 1.96 to 2.85, from block plans 1.23 to 1.70 (church: 1.40 before too). Above 1.8 = look hard.
GAPLUG itself has 2.7 (blotched ochre paint): it is the target for geometry and grain, no zero line for this number.
"""
import os, sys
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as ndi
REF = 'F:/SUN-DEV/modernization/graphics/building_upscales/fitted/GAPLUG/GAPLUG_neutral_4x.png'


def measure(m, a=None):
    on = m[..., 3] > 250
    if a is not None: on &= ndi.maximum_filter(a, 9) < 20
    on = ndi.binary_erosion(on, iterations=6); l = cv2.cvtColor(m[..., :3].astype(np.float32) / 255, cv2.COLOR_RGB2LAB); r = []
    for x in (l[..., 1:3], np.dstack([l[..., 0]] * 2)):
        b = lambda s: cv2.GaussianBlur(x, (0, 0), s)
        e = lambda d: float(np.sqrt((d ** 2).sum(-1))[on].mean())
        r.append((e(b(2.) - b(6.)), e(x - b(1.))))
    return r[0][0] / r[0][1], r[0][0], r[1][0] / r[1][1]


if __name__ == '__main__':
    print('%-28s cloud %.2f mid %.2f light %.2f' % ('GAPLUG', *measure(np.asarray(Image.open(REF).convert('RGBA')))))
    for d in sys.argv[1:]:
        d = d.rstrip('/'); c = measure(np.asarray(Image.open(d + '/master4x.png')), np.asarray(Image.open(d + '/accent4x.png')))
        print('%-28s cloud %.2f mid %.2f light %.2f%s' % (os.path.basename(d), *c, '  LOOK' if c[0] > 1.8 else ''))
