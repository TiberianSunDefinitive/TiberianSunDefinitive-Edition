"""Puts the recessed box end of the clean CA0010 under the long module of the garrisoned one too, behind the sandbags. Run after ca0010_build.py.
Reads trial/CA0010_T0_mod, writes trial/CA0010_T0_mod2."""
import os, sys, shutil; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ca0010 as B
from podlib import *
R = B.G if hasattr(B, 'G') else 'F:/SUN-DEV/modernization/graphics/garrison_art/'; TT = os.path.join(os.environ['TEMP'], 'ca0010_rec').replace('\\', '/'); K = 'keep(bagsL); keep(bagsR); keep(bagsF)'
os.makedirs(TT, exist_ok=True)
fit = np.asarray(Image.open(R+'trial/CA0010_T0_mod/master4x.png'), np.float32).copy()
n = B.build(TT+'/nobag', [(K, "np.save(%r, bagsR); keep(bagsL); keep(bagsF)" % (TT+'/b.npy'))]); mk = np.load(TT+'/b.npy')
p = Pic(n.copy()); B.recess(p); o = np.dstack([p.C, p.A*255]); d = (np.abs(o-n).max(-1) > .6)
for c in (slice(0, 3), slice(3, 4)): fit[..., c] = np.where(d[..., None], fit[..., c]*mk[..., None]+o[..., c]*(1-mk[..., None]), fit[..., c])
t = R+'trial/CA0010_T0_mod2'; os.makedirs(t, exist_ok=True); [shutil.copy(R+'trial/CA0010_T0_mod/'+f, t) for f in ('fit.json', 'accent4x.png')]
Image.fromarray(fit.clip(0, 255).round().astype(np.uint8)).save(t+'/master4x.png'); ys, xs = np.nonzero(d); print('changed', d.sum(), xs.min(), xs.max(), ys.min(), ys.max())
