"""Leftover green of the colour key in icicles and snow edges becomes blue-grey ice. `py ice_green.py DIR ... [--write]`"""
import sys, numpy as np
from PIL import Image
from scipy.ndimage import label, find_objects
w = '--write' in sys.argv
for d in [a for a in sys.argv[1:] if a[0] != '-']:
    m = np.asarray(Image.open(d+'/master4x.png').convert('RGBA'), np.float32).copy(); R, G, B, A = m.transpose(2, 0, 1); Y = .3*R+.59*G+.11*B
    q = (G > R+5) & (G > B+5) & (A > 20) & (Y > 80); l, n = label(q, np.ones((3, 3))); L = [(int((l[s] == i+1).sum()), s[1].start, s[0].start, s[1].stop, s[0].stop) for i, s in enumerate(find_objects(l))]
    print(d[-13:], int(q.sum()), sorted(L)[::-1][:6])
    if w: m[q, :3] = np.clip(Y[q][:, None]*np.array([.94, 1.0, 1.10]), 0, 255); Image.fromarray(m.round().astype(np.uint8)).save(d+'/master4x.png')
