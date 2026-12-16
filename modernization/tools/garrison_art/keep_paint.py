"""keep_paint.py KEY DIR: banner, plates and sandbags of a finished drawing from their clean sources, never from the model.

Told to keep the colour key pure, the model returns banner and plates flat. The banner's old pixels are good and its place is known (same
canvas): copied, colour and accent plane. The plates are rendered new (plates.py) and lie behind the sandbags of the plan.
`art` in plans.py names the old drawing.
"""
import os, sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, plates as PL
from plans import PLANS


def main(key, d):
    rd = lambda a, n: np.asarray(Image.open('%s/%s4x.png' % (a, n))).astype(np.float32)
    s = os.path.join(P.OUT, PLANS[key].get('art', 'fitted/' + key)); om, oa, m, a = rd(s, 'master'), rd(s, 'accent'), rd(d, 'master'), rd(d, 'accent'); h, w = a.shape
    core = np.zeros(a.shape, bool); lb, n = ndi.label(oa > 110)
    for j, b in enumerate(ndi.find_objects(lb), 1):
        if PL.banner(lb[b] == j): core[b] |= lb[b] == j
    core &= ndi.binary_dilation(a > 110, iterations=3)                                   # only where the new drawing has paint too
    pl = PL.detect(s) + PLANS[key].get('plates', []); pn, pa, pd = PL.render(h, w, pl)
    bg = np.load('%s/inputs/s_%s_layers.npz' % (P.OUT, key))['bags']; f = m[..., :3]
    tan = (f[..., 0] - f[..., 2] > 12) & (a < 60); bag = ndi.gaussian_filter((ndi.binary_closing(tan & (bg > .3), iterations=2)).astype(np.float32), .5)
    near = ndi.binary_dilation(pa > .5, iterations=5); old = ndi.binary_dilation(near & (a > 30), iterations=1) & (bag < .3)      # the model's own plate goes: the wall beside it grows under the new one
    i = ndi.distance_transform_edt(old, return_indices=True)[1]; f = np.where(old[..., None], f[i[0], i[1]], f); m[..., 3] = np.where(old, m[..., 3][i[0], i[1]], m[..., 3]); a[old] = 0
    v = pa * (1 - bag); m[..., :3] = f * (1 - v[..., None]) + pn * v[..., None]; m[..., 3] = np.maximum(m[..., 3], v * 255); a = a * (1 - v) + 255 * (1 - pd) * v
    z = ndi.gaussian_filter(ndi.binary_dilation(core, iterations=1).astype(np.float32), .6) * (om[..., 3] > 200)
    m[..., :3] = m[..., :3] * (1 - z[..., None]) + om[..., :3] * z[..., None]; a = a * (1 - z) + oa * z
    Image.fromarray(m.clip(0, 255).astype(np.uint8)).save(d + '/master4x.png'); Image.fromarray(a.clip(0, 255).astype(np.uint8)).save(d + '/accent4x.png'); print(key, 'banner %d texels, %d plates' % (core.sum(), len(pl)))


if __name__ == '__main__': main(*sys.argv[1:3])
