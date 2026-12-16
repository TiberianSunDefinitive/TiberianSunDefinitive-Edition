import sys; sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art/snowprep')
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
G='F:/SUN-DEV/modernization/graphics/garrison_art/'
for k in ('ABAN06_A0','ABAN08_A0'):
  a=np.asarray(Image.open(G+'trial/%s_sn/master4x.png'%k)).astype(int); b=np.asarray(Image.open(G+'superseded/snow_before_fix/%s_sn/master4x.png'%k)).astype(int)
  d=abs(a-b).max(-1)>0; l,n=ndi.label(ndi.binary_dilation(d,iterations=6)); print(k,a.shape,d.sum()); 
  for s in ndi.find_objects(l): print('  x%d-%d y%d-%d %d'%(s[1].start+6,s[1].stop-6,s[0].start+6,s[0].stop-6,d[s].sum()))
