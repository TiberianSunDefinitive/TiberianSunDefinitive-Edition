import sys; sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art')
import snow_layer as SL, numpy as np
from PIL import Image
G0=SL.G
for k in ('ABAN06_A0','ABAN08_A0'):
    SL.LAYER[k].setdefault('base',G0+'trial/%s_hs'%k); SL.LAYER[k].setdefault('ice',G0+'trial/%s_ice'%k)
SL.G='g/'
if __name__=='__main__':
  for k in ('ABAN06_A0','ABAN08_A0'):
    SL.build(k)
    for n in ('master4x.png','accent4x.png'):
        a,b=[np.asarray(Image.open(p+'trial/%s_sn/'%k+n)).astype(int) for p in ('g/',G0)]
        d=abs(a-b); d=d.max(-1) if d.ndim==3 else d; print(k,n,a.shape,(d>0).sum(),d.max())
