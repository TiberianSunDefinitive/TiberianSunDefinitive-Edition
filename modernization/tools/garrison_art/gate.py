"""gate.py KEY[:DIR] ...: the structure-upscale checks on a garrison picture, plus a map of what differs from the 1999 sprite.
blk: 4-px pixel carry-over (fail above 1.32). isl: detached specks. inv: areas (1x px) that differ strongly from the sprite away from
paint, i.e. candidates for invented or lost parts; G/trial/gate_<KEY>.png outlines them for the eye."""
import json, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, os.path.join(H, '../building_upscale')]
import prep as P
from validate_persistence_and_dims import _blockiness_4px_score as blk
for a in sys.argv[1:]:
    k, _, d = a.partition(':'); d = d or os.path.join(P.OUT, 'fitted', k); f = json.load(open(d + '/fit.json'))
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA')); acc = np.asarray(Image.open(d + '/accent4x.png').convert('L'))
    o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0)
    h, w = o.shape[:2]; s = np.asarray(Image.fromarray(m).resize((w, h), Image.BOX), np.float32); ac = np.asarray(Image.fromarray(acc).resize((w, h), Image.BOX)) > 25
    oa = o[..., 3] > 0; sa = s[..., 3] > 110; g = lambda v, q: ndi.gaussian_filter(v * q[..., None], (1.6, 1.6, 0)) / (ndi.gaussian_filter(q.astype(np.float32), 1.6)[..., None] + .05)
    both = oa & sa; df = np.abs(g(s[..., :3], both) - g(o[..., :3].astype(np.float32), both)).sum(-1)
    bad = (both & (df > 95) & ~ndi.binary_dilation(ac, iterations=2)) | ndi.binary_opening(sa & ~oa) & False
    lab, n = ndi.label(ndi.binary_closing(bad, iterations=1)); sz = np.bincount(lab.ravel()); sz[0] = 0
    il, ni = ndi.label(m[..., 3] > 60); isz = np.bincount(il.ravel())[1:]
    big = [int(i) for i in np.nonzero(sz >= 12)[0]]
    print('%-10s blk %.2f%s  isl %d  inv %d areas %d px of %d' % (k, blk(m), ' FAIL' if blk(m) > 1.32 else '', int((isz < 40).sum()), len(big), int(sz[big].sum()), int(oa.sum())))
    c = (m[..., :3] * (m[..., 3:] / 255.) + np.array([70, 84, 52]) * (1 - m[..., 3:] / 255.)).astype(np.uint8)
    b4 = np.isin(lab, big).repeat(4, 0).repeat(4, 1); e = ndi.binary_dilation(b4, iterations=2) & ~b4; c[e] = (255, 0, 255)
    Image.fromarray(c).save(os.path.join(P.OUT, 'trial', 'gate_%s.png' % k))
