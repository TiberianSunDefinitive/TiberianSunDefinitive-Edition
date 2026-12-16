import numpy as np; from PIL import Image; from scipy import ndimage as ndi
G='F:/SUN-DEV/modernization/graphics/garrison_art/'
for k in ('ABAN06_A0','ABAN08_A0'):
    a,b=[np.asarray(Image.open(G+d+k+'_sn/master4x.png')).astype(int) for d in ('superseded/snow_before_fix/','trial/')]; d=np.abs(a-b).max(-1)>0
    l,n=ndi.label(ndi.binary_dilation(d,iterations=3)); print(k,b.shape,d.sum(),[(s[1].start+3,s[0].start+3,s[1].stop-3,s[0].stop-3) for s in ndi.find_objects(l)])
    print(open(G+'superseded/snow_before_fix/'+k+'_sn/accent4x.png','rb').read()==open(G+'trial/'+k+'_sn/accent4x.png','rb').read())
