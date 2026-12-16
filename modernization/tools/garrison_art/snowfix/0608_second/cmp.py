import numpy as np; from PIL import Image; from scipy import ndimage as ndi
for k in ('06','08'):
    L=lambda d,n:np.asarray(Image.open(d+k+'/'+n)).astype(int)
    a,b=L('start','master4x.png'),L('out','master4x.png'); d=abs(a-b).max(-1); print(k,a.shape==b.shape,(d>0).sum(),'accent same',(L('start','accent4x.png')==L('out','accent4x.png')).all())
    l,n=ndi.label(ndi.binary_dilation(d>0,iterations=4))
    for s in ndi.find_objects(l): print('   x%d-%d y%d-%d n%d max%d'%(s[1].start+4,s[1].stop-4,s[0].start+4,s[0].stop-4,(d[s]>0).sum(),d[s].max()))
    m=np.zeros(d.shape+(3,),np.uint8); m[...]=(b[...,:3]//3); m[d>0]=(255,60,60); Image.fromarray(m).resize((d.shape[1]*2,d.shape[0]*2),0).save('m%s.png'%k)
