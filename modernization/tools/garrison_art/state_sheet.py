"""state_sheet.py REJECTED,KEYS OUT: all _T0 buildings on one sheet, passed ones first."""
import sys,os
import numpy as np
from PIL import Image,ImageDraw
G='F:/SUN-DEV/modernization/graphics/garrison_art/'; os.chdir(G)
def pic(d):
    m=np.asarray(Image.open(d+'/master4x.png').convert('RGBA'),np.float32); a=np.asarray(Image.open(d+'/accent4x.png').convert('L'),np.float32)[...,None]/255
    c=m[...,:3]*(1-a)+a*m[...,:3].mean(-1,keepdims=True)/200*np.array([228,172,44.]); al=m[...,3:]/255
    return Image.fromarray(np.clip(c*al+np.array([70,84,52.])*(1-al),0,255).astype(np.uint8))
BAD=set(sys.argv[1].split(',')); out=sys.argv[2]
K=sorted(k for k in os.listdir('fitted') if k.endswith('T0')); K=[k for k in K if k not in BAD]+[k for k in K if k in BAD]
s=Image.new('RGB',(7*340,4*330),(18,18,22)); d_=ImageDraw.Draw(s)
for i,k in enumerate(K):
    d=G+('trial/%s_r_%s'%(k,k) if k in BAD else 'fitted/'+k)
    if not os.path.exists(d): print('missing',d); d=G+'fitted/'+k
    im=pic(d); im.thumbnail((336,300)); s.paste(im,(i%7*340,i//7*330+22)); d_.text((i%7*340+6,i//7*330+5),k+('  not yet' if k in BAD else '  passed'),fill='orange' if k in BAD else 'lime')
s.save(out)
